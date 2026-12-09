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
#include <QSettings>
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

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QSettings compareSettings()
{
    return QSettings(QSettings::defaultFormat(),
                     QSettings::UserScope,
                     QStringLiteral("LiHao"),
                     QStringLiteral("Compare"));
}

const int kHomeSessionLimit = 12;
const int kMaximumOpenSessions = 64;

workflowux::TextPageContract* textDropPage(QWidget* target, const QWidget* owner)
{
    QWidget* current = target;
    while (current && current != owner) {
        if (auto* page = dynamic_cast<workflowux::TextPageContract*>(current)) {
            return page;
        }
        current = current->parentWidget();
    }
    return 0;
}

workflowux::TextPageContract* textPageContract(QWidget* page)
{
    return page ? dynamic_cast<workflowux::TextPageContract*>(page) : nullptr;
}

QString dropBusyText()
{
    return text("文本比较正在运行，暂不能替换输入；请等待当前比较结束。");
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

QVector<WorkspaceControl> workspaceControls(const QString& workflowId)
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

bool readWorkspace64(const QJsonObject& state,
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

QString originName(texttask::TextInputOrigin origin)
{
    switch (origin) {
    case texttask::TextInputOrigin::DirectPage:
        return QStringLiteral("direct-page");
    case texttask::TextInputOrigin::FileDrop:
        return QStringLiteral("file-drop");
    case texttask::TextInputOrigin::Unknown:
        break;
    }
    return QStringLiteral("unknown");
}

bool parseTextInputOrigin(const QJsonValue& value,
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

QString compactPathName(const QString& path)
{
    const QFileInfo info(path);
    const QString name = info.fileName();
    return name.isEmpty() ? QDir::toNativeSeparators(path) : name;
}

QJsonObject legacyBinaryState(const bincompare::CompareSession& session)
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

QStringList visibleSessionPaths(const QString& workflowId,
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

bool readSetting64(QSettings* settings, const QString& key, quint64* value)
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

} // namespace

CompareWindow::CompareWindow(QWidget* parent)
    : QMainWindow(parent),
      saveSessionAction_(new QAction(text("保存会话"), this)),
      saveSessionAsAction_(new QAction(text("会话另存为"), this)),
      loadSessionAction_(new QAction(text("载入会话"), this)),
      lockSessionAction_(new QAction(text("锁定会话"), this)),
      saveWorkspaceAction_(new QAction(text("保存完整工作区"), this)),
      loadWorkspaceAction_(new QAction(text("载入完整工作区"), this)),
      binaryCompareAction_(new QAction(text("二进制比较"), this)),
      folderCompareAction_(new QAction(text("比较文件夹"), this)),
      textCompareAction_(new QAction(text("比较文本"), this)),
      clipboardCompareAction_(new QAction(apptheme::icon(apptheme::IconId::Clipboard),
                                          text("剪贴板比较"), this)),
      textMergeAction_(new QAction(text("三方合并文本"), this)),
      folderMergeAction_(new QAction(text("三方合并文件夹"), this)),
      imageCompareAction_(new QAction(text("比较图像"), this)),
      archiveCompareAction_(new QAction(text("比较压缩包 (ZIP/TAR/GZ/7z/RAR)"), this)),
      tableCompareAction_(new QAction(text("比较 CSV / TSV / HTML / XLSX 表格"), this)),
      executableCompareAction_(new QAction(text("比较 EXE/DLL 版本信息"), this)),
      mediaCompareAction_(new QAction(text("比较音频媒体标签"), this)),
      registryCompareAction_(new QAction(text("比较 .reg 注册表导出"), this)),
      workbenchAction_(new QAction(text("主页"), this)),
      viewRecompareAction_(new QAction(text("重新比较"), this)),
      nextFileAction_(new QAction(text("下一差异文件"), this)),
      prevFileAction_(new QAction(text("上一差异文件"), this)),
      parentDirAction_(new QAction(text("返回父文件夹"), this)),
      copyRightNextAction_(new QAction(text("复制到右侧并打开下一差异文件"), this)),
      copyLeftNextAction_(new QAction(text("复制到左侧并打开下一差异文件"), this)),
      statusRestoreTimer_(new QTimer(this))
{
    qApp->installEventFilter(this);
    static const bool quickStyleConfigured = []() {
        QQuickStyle::setStyle(QStringLiteral("Basic"));
        return true;
    }();
    Q_UNUSED(quickStyleConfigured);

    setWindowFlags(windowFlags() | Qt::FramelessWindowHint);
    setWindowIcon(QIcon(QStringLiteral(":/app/app_icon.ico")));
    setWindowTitle(text("Compare 对比大师"));
    setAcceptDrops(true);
    resize(1360, 860);
    setMinimumSize(760, 520);
    statusRestoreTimer_->setSingleShot(true);
    connect(statusRestoreTimer_, &QTimer::timeout, this, &CompareWindow::clearStatus);
    applyStyle();
    connect(&PreferencesBus::instance(), &PreferencesBus::preferencesChanged, this, [this]() {
        updateFormatActions();
        applyStyle();
    });
    if (QGuiApplication::styleHints()) {
        connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged,
                this, [this](Qt::ColorScheme) {
            if (apptheme::currentMode() == apptheme::Mode::System) {
                applyStyle();
            }
        });
    }

    QAction* helpAction = new QAction(text("使用帮助"), this);
    QAction* aboutAction = new QAction(text("关于 Compare"), this);
    QAction* settingsAction = new QAction(text("设置"), this);
    const auto describeAction = [](QAction* action, const QString& objectName,
                                   const QString& description) {
        action->setObjectName(objectName);
        action->setToolTip(description);
        action->setStatusTip(description);
        action->setWhatsThis(description);
    };
    describeAction(viewRecompareAction_, QStringLiteral("viewRecompareAction"),
                   text("按当前视图的输入和规则重新比较；三方合并/同步保留各自确认流程。"));
    viewRecompareAction_->setProperty("viewActionModel", true);
    viewRecompareAction_->setProperty("commandId", QStringLiteral("recompare"));
    viewRecompareAction_->setVisible(false);
    helpAction->setObjectName(QStringLiteral("helpAction"));
    aboutAction->setObjectName(QStringLiteral("aboutAction"));
    settingsAction->setObjectName(QStringLiteral("settingsAction"));
    QAction* cmdPaletteAction = new QAction(text("命令面板"), this);
    cmdPaletteAction->setObjectName(QStringLiteral("cmdPaletteAction"));
    workflowux::bindCustomShortcut(cmdPaletteAction, QStringLiteral("cmdPalette"),
                                   QKeySequence(QStringLiteral("Ctrl+K")));
    cmdPaletteAction->setShortcutContext(Qt::WindowShortcut);
    addAction(cmdPaletteAction);
    connect(cmdPaletteAction, &QAction::triggered, this, &CompareWindow::showCmdPalette);
    helpAction->setShortcut(QKeySequence::HelpContents);
    QShortcut* saveShortcut = new QShortcut(QKeySequence::Save, this);
    saveShortcut->setContext(Qt::WindowShortcut);
    connect(saveShortcut, &QShortcut::activated, this, &CompareWindow::saveActiveOrSession);
    QShortcut* printShortcut = new QShortcut(QKeySequence::Print, this);
    workflowux::bindCustomShortcut(printShortcut, QStringLiteral("printPreview"),
                                   QKeySequence(QKeySequence::Print));
    printShortcut->setContext(Qt::WindowShortcut);
    connect(printShortcut, &QShortcut::activated, this, [this]() { printActivePage(false); });
    QShortcut* closeTabSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+W")), this);
    closeTabSc->setContext(Qt::WindowShortcut);
    connect(closeTabSc, &QShortcut::activated, this, [this]() {
        const int idx = activeSessionIndex();
        if (idx >= 0 && workflowStack_->currentWidget() != workbenchPage_) {
            closeSession(idx);
        }
    });
    QShortcut* nextTabSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Tab")), this);
    nextTabSc->setContext(Qt::WindowShortcut);
    connect(nextTabSc, &QShortcut::activated, this, [this]() {
        if (sessions_.size() > 1) {
            const int cur = activeSessionIndex();
            activateSession((cur + 1) % sessions_.size());
        }
    });
    QShortcut* prevTabSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Tab")), this);
    prevTabSc->setContext(Qt::WindowShortcut);
    connect(prevTabSc, &QShortcut::activated, this, [this]() {
        if (sessions_.size() > 1) {
            const int cur = activeSessionIndex();
            activateSession((cur - 1 + sessions_.size()) % sessions_.size());
        }
    });
    QShortcut* recompareSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+R")), this);
    recompareSc->setContext(Qt::WindowShortcut);
    connect(recompareSc, &QShortcut::activated, this, [this]() {
        QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        if (!current || current == workbenchPage_) return;
        startWorkflowCompare(current);
    });
    QShortcut* focusPathSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+L")), this);
    focusPathSc->setContext(Qt::WindowShortcut);
    connect(focusPathSc, &QShortcut::activated, this, [this]() {
        QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        if (!current || current == workbenchPage_) return;
        if (auto* bin = qobject_cast<BinaryComparePage*>(current)) {
            bin->focusLeftPath();
            return;
        }
        const QList<QLineEdit*> edits = current->findChildren<QLineEdit*>();
        for (QLineEdit* edit : edits) {
            if (edit->isVisible() && edit->isEnabled()
                && edit->objectName().contains(QStringLiteral("Left"), Qt::CaseInsensitive)) {
                edit->setFocus(Qt::ShortcutFocusReason);
                edit->selectAll();
                return;
            }
        }
        const QList<QComboBox*> combos = current->findChildren<QComboBox*>();
        for (QComboBox* combo : combos) {
            if (combo->isVisible() && combo->isEditable() && combo->lineEdit()
                && combo->objectName().contains(QStringLiteral("Left"), Qt::CaseInsensitive)) {
                combo->lineEdit()->setFocus(Qt::ShortcutFocusReason);
                combo->lineEdit()->selectAll();
                return;
            }
        }
    });
    loadSessionAction_->setShortcut(QKeySequence(text("Ctrl+O")));
    saveWorkspaceAction_->setShortcut(QKeySequence(text("Ctrl+Alt+S")));
    loadWorkspaceAction_->setShortcut(QKeySequence(text("Ctrl+Alt+O")));
    describeAction(saveWorkspaceAction_, QStringLiteral("saveWorkspaceAction"),
                   text("保存当前全部会话和窗口状态为完整工作区。"));
    describeAction(loadWorkspaceAction_, QStringLiteral("loadWorkspaceAction"),
                   text("载入完整工作区并恢复其中的会话。"));
    describeAction(saveSessionAction_, QStringLiteral("saveSessionAction"),
                   text("保存当前会话，便于以后继续载入。"));
    describeAction(saveSessionAsAction_, QStringLiteral("saveSessionAsAction"),
                   text("把当前会话另存为新的会话文件。"));
    describeAction(loadSessionAction_, QStringLiteral("loadSessionAction"),
                   text("载入已有 Compare 会话文件。"));
    describeAction(lockSessionAction_, QStringLiteral("lockSessionAction"),
                   text("锁定或解锁当前会话，避免误改参数。"));
    describeAction(binaryCompareAction_, QStringLiteral("binaryCompareAction"),
                   text("新建二进制/十六进制比较会话，支持超大文件逐字节比较与十六进制编辑。"));
    describeAction(folderCompareAction_, QStringLiteral("folderCompareAction"),
                   text("新建递归文件夹比较会话；文件夹同步预览在此页面内打开。"));
    describeAction(textCompareAction_, QStringLiteral("textCompareAction"),
                   text("新建文本比较会话，自动识别编码并支持双栏高亮编辑。"));
    describeAction(clipboardCompareAction_, QStringLiteral("clipboardCompareAction"),
                   text("新建剪贴板文本比较会话；直接粘贴两段文本即时对比，无需先保存为文件。"));
    describeAction(textMergeAction_, QStringLiteral("textMergeAction"),
                   text("新建三方文本合并会话；选择基准、左侧和右侧文本。"));
    describeAction(folderMergeAction_, QStringLiteral("folderMergeAction"),
                   text("新建三方文件夹合并会话；输出到独立空目录。"));
    describeAction(imageCompareAction_, QStringLiteral("imageCompareAction"),
                   text("新建图像像素比较会话，支持 PNG、JPG、BMP、GIF、TIFF、WebP 等常见图像格式。"));
    describeAction(archiveCompareAction_, QStringLiteral("archiveCompareAction"),
                   text("新建压缩包比较会话（只读支持 ZIP/ZIP64、TAR、TAR.GZ/GZ、7z、RAR 条目比较与内容下钻）。"));
    describeAction(tableCompareAction_, QStringLiteral("tableCompareAction"),
                   text("新建 CSV/TSV/HTML/XLSX 表格比较会话。"));
    describeAction(executableCompareAction_, QStringLiteral("executableCompareAction"),
                   text("新建 EXE/DLL 版本信息比较会话；比较元数据，不比较完整程序字节。"));
    describeAction(mediaCompareAction_, QStringLiteral("mediaCompareAction"),
                   text("新建媒体标签比较会话；比较标签和流信息，不比较音频波形。"));
    describeAction(registryCompareAction_, QStringLiteral("registryCompareAction"),
                   text("新建 .reg 注册表导出比较会话；不读取或修改系统注册表。"));
    describeAction(nextFileAction_, QStringLiteral("nextDiffFileAction"),
                   text("在当前子会话中原地切换到父文件夹的下一个差异或单侧文件。"));
    describeAction(prevFileAction_, QStringLiteral("prevDiffFileAction"),
                   text("在当前子会话中原地切换到父文件夹的上一个差异或单侧文件。"));
    describeAction(parentDirAction_, QStringLiteral("parentFolderAction"),
                   text("返回当前子会话所属的父文件夹比较并定位到当前文件。"));
    describeAction(copyRightNextAction_, QStringLiteral("copyToRightNextAction"),
                   text("安全复制当前文件到右侧，并自动打开父文件夹的下一差异文件。"));
    describeAction(copyLeftNextAction_, QStringLiteral("copyToLeftNextAction"),
                   text("安全复制当前文件到左侧，并自动打开父文件夹的下一差异文件。"));
    nextFileAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+M")));
    prevFileAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+M")));
    parentDirAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Up")));
    copyRightNextAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+R")));
    copyLeftNextAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+L")));
    nextFileAction_->setShortcutContext(Qt::WindowShortcut);
    prevFileAction_->setShortcutContext(Qt::WindowShortcut);
    parentDirAction_->setShortcutContext(Qt::WindowShortcut);
    copyRightNextAction_->setShortcutContext(Qt::WindowShortcut);
    copyLeftNextAction_->setShortcutContext(Qt::WindowShortcut);
    nextFileAction_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    prevFileAction_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    parentDirAction_->setIcon(apptheme::icon(apptheme::IconId::FolderCompare));
    copyRightNextAction_->setIcon(apptheme::icon(apptheme::IconId::CopyRight));
    copyLeftNextAction_->setIcon(apptheme::icon(apptheme::IconId::CopyLeft));
    nextFileAction_->setEnabled(false);
    prevFileAction_->setEnabled(false);
    parentDirAction_->setEnabled(false);
    copyRightNextAction_->setEnabled(false);
    copyLeftNextAction_->setEnabled(false);
    connect(nextFileAction_, &QAction::triggered, this, [this]() { stepChildFile(1); });
    connect(prevFileAction_, &QAction::triggered, this, [this]() { stepChildFile(-1); });
    connect(parentDirAction_, &QAction::triggered, this, &CompareWindow::gotoParentFolder);
    connect(copyRightNextAction_, &QAction::triggered, this, [this]() { copyChildAndNext(true); });
    connect(copyLeftNextAction_, &QAction::triggered, this, [this]() { copyChildAndNext(false); });
    updateFormatActions();
    lockSessionAction_->setCheckable(true);
    lockSessionAction_->setEnabled(false);
    workflowux::bindCustomShortcut(folderCompareAction_, QStringLiteral("folderCompare"),
                                   QKeySequence(text("Ctrl+Shift+D")));
    workflowux::bindCustomShortcut(textCompareAction_, QStringLiteral("textCompare"),
                                   QKeySequence(text("Ctrl+Shift+T")));
    workflowux::bindCustomShortcut(clipboardCompareAction_, QStringLiteral("clipboardCompare"),
                                   QKeySequence(text("Ctrl+Shift+C")));
    textMergeAction_->setShortcut(QKeySequence(text("Ctrl+Shift+G")));
    folderMergeAction_->setShortcut(QKeySequence(text("Ctrl+Shift+F")));
    imageCompareAction_->setShortcut(QKeySequence(text("Ctrl+Shift+I")));
    archiveCompareAction_->setShortcut(QKeySequence(text("Ctrl+Shift+Z")));
    tableCompareAction_->setShortcut(QKeySequence(text("Ctrl+Shift+B")));
    executableCompareAction_->setShortcut(QKeySequence(text("Ctrl+Shift+V")));
    mediaCompareAction_->setShortcut(QKeySequence(text("Ctrl+Shift+M")));
    registryCompareAction_->setShortcut(QKeySequence(text("Ctrl+Shift+R")));

    saveSessionAction_->setIcon(apptheme::icon(apptheme::IconId::Save));
    loadSessionAction_->setIcon(apptheme::icon(apptheme::IconId::Open));
    binaryCompareAction_->setIcon(apptheme::icon(apptheme::IconId::Binary));
    folderCompareAction_->setIcon(apptheme::icon(apptheme::IconId::FolderCompare));
    textCompareAction_->setIcon(apptheme::icon(apptheme::IconId::TextCompare));
    textMergeAction_->setIcon(apptheme::icon(apptheme::IconId::TextMerge));
    folderMergeAction_->setIcon(apptheme::icon(apptheme::IconId::FolderMerge));
    imageCompareAction_->setIcon(apptheme::icon(apptheme::IconId::ImageCompare));
    archiveCompareAction_->setIcon(apptheme::icon(apptheme::IconId::ArchiveCompare));
    tableCompareAction_->setIcon(apptheme::icon(apptheme::IconId::TableCompare));
    executableCompareAction_->setIcon(apptheme::icon(apptheme::IconId::ExecutableCompare));
    mediaCompareAction_->setIcon(apptheme::icon(apptheme::IconId::MediaCompare));
    registryCompareAction_->setIcon(apptheme::icon(apptheme::IconId::RegistryCompare));

    menuBar()->setObjectName(QStringLiteral("unusedNativeMenuBar"));
    menuBar()->hide();
    menuBar()->setMaximumHeight(0);
    classicMenuBar_ = new QMenuBar(this);
    classicMenuBar_->setObjectName(QStringLiteral("sessionMenuBar"));
    classicMenuBar_->hide();
    classicMenuBar_->setMaximumHeight(0);
    QMenu* sessionMenu = new QMenu(text("会话(S)"), this);
    sessionMenu->setObjectName(QStringLiteral("sessionMenu"));
    newSessionMenu_ = sessionMenu->addMenu(text("新建会话(N)"));
    newSessionMenu_->setObjectName(QStringLiteral("newSessionMenu"));
    newSessionMenu_->menuAction()->setObjectName(QStringLiteral("newSessionRootAction"));
    newSessionMenu_->menuAction()->setToolTip(
        text("按比较类型新建会话，入口与成熟比较工具习惯保持一致。"));
    newSessionMenu_->menuAction()->setStatusTip(newSessionMenu_->menuAction()->toolTip());
    newSessionMenu_->menuAction()->setWhatsThis(newSessionMenu_->menuAction()->toolTip());
    newSessionMenu_->addAction(binaryCompareAction_);
    newSessionMenu_->addSeparator();
    newSessionMenu_->addAction(folderCompareAction_);
    newSessionMenu_->addAction(folderMergeAction_);
    newSessionMenu_->addSeparator();
    newSessionMenu_->addAction(textCompareAction_);
    newSessionMenu_->addAction(clipboardCompareAction_);
    newSessionMenu_->addAction(textMergeAction_);
    newSessionMenu_->addSeparator();
    newSessionMenu_->addAction(tableCompareAction_);
    newSessionMenu_->addAction(imageCompareAction_);
    newSessionMenu_->addAction(archiveCompareAction_);
    newSessionMenu_->addAction(executableCompareAction_);
    newSessionMenu_->addAction(mediaCompareAction_);
    newSessionMenu_->addAction(registryCompareAction_);
    sessionMenu->addSeparator();
    sessionMenu->addAction(workbenchAction_);
    sessionMenu->addSeparator();
    sessionMenu->addAction(nextFileAction_);
    sessionMenu->addAction(prevFileAction_);
    sessionMenu->addAction(parentDirAction_);
    sessionMenu->addAction(copyRightNextAction_);
    sessionMenu->addAction(copyLeftNextAction_);
    sessionMenu->addSeparator();
    sessionMenu->addAction(viewRecompareAction_);
    sessionMenu->addSeparator();
    sessionMenu->addAction(saveSessionAction_);
    sessionMenu->addAction(saveSessionAsAction_);
    sessionMenu->addAction(loadSessionAction_);
    sessionMenu->addAction(lockSessionAction_);
    sessionMenu->addSeparator();
    sessionMenu->addAction(saveWorkspaceAction_);
    sessionMenu->addAction(loadWorkspaceAction_);
    QMenu* fileMenu = new QMenu(text("文件(F)"), this);
    fileMenu->addAction(loadSessionAction_);
    fileMenu->addAction(saveSessionAction_);
    fileMenu->addAction(loadWorkspaceAction_);
    fileMenu->addAction(saveWorkspaceAction_);
    fileMenu->addSeparator();
    fileMenu->addAction(binaryCompareAction_);
    fileMenu->addAction(folderCompareAction_);
    fileMenu->addAction(textCompareAction_);
    fileMenu->addAction(textMergeAction_);
    fileMenu->addAction(folderMergeAction_);
    fileMenu->addAction(imageCompareAction_);
    fileMenu->addAction(archiveCompareAction_);
    fileMenu->addAction(tableCompareAction_);
    fileMenu->addAction(executableCompareAction_);
    fileMenu->addAction(mediaCompareAction_);
    fileMenu->addAction(registryCompareAction_);
    QMenu* toolsMenu = new QMenu(text("工具(T)"), this);
    toolsMenu->addAction(settingsAction);
    QMenu* helpMenu = new QMenu(text("帮助(H)"), this);
    helpMenu->addAction(helpAction);
    helpMenu->addSeparator();
    helpMenu->addAction(aboutAction);
    defaultMenus_ = {sessionMenu, fileMenu, toolsMenu, helpMenu};
    for (QMenu* menu : defaultMenus_) {
        classicMenuBar_->addMenu(menu);
    }
    const auto registerMenuShortcuts = [this](auto& self, QMenu* menu) -> void {
        if (!menu) return;
        for (QAction* act : menu->actions()) {
            if (!act) continue;
            if (QMenu* sub = act->menu()) {
                self(self, sub);
            } else if (!act->shortcut().isEmpty() && !actions().contains(act)) {
                addAction(act);
            }
        }
    };
    for (QMenu* menu : defaultMenus_) {
        registerMenuShortcuts(registerMenuShortcuts, menu);
    }
    appMenus_.session = {newSessionMenu_->menuAction(), workbenchAction_,
                         nextFileAction_, prevFileAction_, parentDirAction_,
                         copyRightNextAction_, copyLeftNextAction_,
                         loadSessionAction_, saveSessionAction_, saveSessionAsAction_,
                         lockSessionAction_, loadWorkspaceAction_, saveWorkspaceAction_};
    appMenus_.settings = settingsAction;
    appMenus_.help = {helpAction, aboutAction};

    workbenchAction_->setObjectName(text("workbenchAction"));
    workbenchAction_->setIcon(apptheme::icon(apptheme::IconId::Home));

    sessionTabs_ = workflowux::createTitle(this, text("二进制比较"));
    sessionTabs_->removeTab(0);
    sessionTabs_->setTabsClosable(true);
    sessionTabs_->setMovable(true);
    sessionTabs_->setSelectionBehaviorOnRemove(QTabBar::SelectPreviousTab);
    sessionTabs_->setAccessibleName(text("会话标签"));
    sessionTabs_->setToolTip(text("选择、关闭、拖动重排或向下拖出到独立新窗口"));
    sessionTabs_->setContextMenuPolicy(Qt::CustomContextMenu);
    sessionTabs_->installEventFilter(this);
    connect(sessionTabs_, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        const int idx = sessionTabs_->tabAt(pos);
        if (idx < 0 || idx >= sessions_.size()) return;
        QMenu menu(this);
        QAction* detachAct = menu.addAction(text("在独立新窗口中打开"));
        connect(detachAct, &QAction::triggered, this, [this, idx]() {
            detachSessionToNewWindow(idx);
        });
        QAction* closeAct = menu.addAction(text("关闭此标签"));
        connect(closeAct, &QAction::triggered, this, [this, idx]() {
            closeSession(idx);
        });
        menu.exec(sessionTabs_->mapToGlobal(pos));
    });
    titleBar_ = new TitleBar(sessionTabs_, this);

    auto* newWinSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+N")), this);
    workflowux::bindCustomShortcut(newWinSc, QStringLiteral("newWindow"),
                                   QKeySequence(QStringLiteral("Ctrl+N")));
    newWinSc->setContext(Qt::WindowShortcut);
    connect(newWinSc, &QShortcut::activated, this, &CompareWindow::openNewWindow);
    auto* cmdPalSc2 = new QShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+P")), this);
    cmdPalSc2->setContext(Qt::WindowShortcut);
    connect(cmdPalSc2, &QShortcut::activated, this, &CompareWindow::openCmdPalette);
    titleBar_->addButton()->setMenu(newSessionMenu_);
    mainMenuPopup_ = new QMenu(this);
    mainMenuPopup_->setObjectName(QStringLiteral("mainMenuPopup"));
    connect(mainMenuPopup_, &QMenu::aboutToShow, this, [this]() {
        const auto hasVisibleAction = [](auto& self, const QMenu* menu) -> bool {
            if (!menu) return false;
            for (QAction* act : menu->actions()) {
                if (!act || act->isSeparator() || !act->isVisible()) continue;
                if (QMenu* sub = act->menu()) {
                    if (self(self, sub)) return true;
                } else {
                    return true;
                }
            }
            return false;
        };
        const QList<QAction*> old = mainMenuPopup_->actions();
        for (QAction* a : old) {
            mainMenuPopup_->removeAction(a);
        }
        for (QAction* top : classicMenuBar_->actions()) {
            if (!top || !top->isVisible()) continue;
            if (QMenu* sub = top->menu()) {
                if (!hasVisibleAction(hasVisibleAction, sub)) continue;
            }
            mainMenuPopup_->addAction(top);
        }
    });
    titleBar_->menuButton()->setMenu(mainMenuPopup_);
    connect(titleBar_, &TitleBar::homeClicked, this, &CompareWindow::showWorkbench);
    connect(titleBar_, &TitleBar::searchClicked, this, &CompareWindow::showCmdPalette);
    connect(titleBar_, &TitleBar::themeToggled, this, [this]() {
        setThemeMode(isDarkTheme() ? QStringLiteral("light") : QStringLiteral("dark"));
    });
    connect(titleBar_, &TitleBar::minClicked, this, &QWidget::showMinimized);
    connect(titleBar_, &TitleBar::maxClicked, this, [this]() {
        if (isMaximized()) {
            showNormal();
        } else {
            showMaximized();
        }
    });
    connect(titleBar_, &TitleBar::closeClicked, this, &QWidget::close);

    workflowStack_ = new QStackedWidget(this);
    workflowStack_->setObjectName(text("workflowStack"));
    connect(workflowStack_, &QStackedWidget::currentChanged, this, [this](int) {
        syncMenus();
    });
    QQuickWidget* navigation = new QQuickWidget(workflowStack_);
    navigation->setObjectName(text("modernNavigation"));
    navigation->setResizeMode(QQuickWidget::SizeRootObjectToView);
    navigation->setClearColor(Qt::transparent);
    navigation->engine()->addImageProvider(
        QStringLiteral("themeicon"), apptheme::createIconProvider());
    navigation->rootContext()->setContextProperty(QStringLiteral("workspace"), this);
    navigation->rootContext()->setContextProperty(
        QStringLiteral("applicationVersion"),
        QStringLiteral(BINARY_FILE_COMPARER_VERSION));
    navigation->setSource(QUrl(QStringLiteral("qrc:/modern/ModernNavigation.qml")));
    workbenchPage_ = navigation;
    workbenchPage_->setObjectName(text("workbenchPage"));
    workflowStack_->addWidget(workbenchPage_);

    QWidget* workspaceShell = new QWidget(this);
    workspaceShell->setObjectName(QStringLiteral("workspaceShell"));
    QVBoxLayout* workspaceShellLayout = new QVBoxLayout(workspaceShell);
    workspaceShellLayout->setContentsMargins(0, 0, 0, 0);
    workspaceShellLayout->setSpacing(0);
    workspaceShellLayout->addWidget(titleBar_);
    workspaceShellLayout->addWidget(classicMenuBar_);
    workspaceShellLayout->addWidget(workflowStack_, 1);
    setCentralWidget(workspaceShell);

    connect(sessionTabs_, &QTabBar::currentChanged, this, [this](int index) {
        if (!synchronizingSessionTabs_ && index >= 0) {
            activateSession(index);
        }
    });
    connect(sessionTabs_, &QTabBar::tabCloseRequested,
            this, &CompareWindow::closeSession);
    connect(sessionTabs_, &QTabBar::tabMoved,
            this, &CompareWindow::moveSession);

    statusBar()->setObjectName(QStringLiteral("workspaceMessageBar"));
    statusBar()->setSizeGripEnabled(false);
    statusBar()->setMinimumHeight(0);
    statusBar()->setMaximumHeight(0);
    connect(statusBar(), &QStatusBar::messageChanged, this, [this](const QString& message) {
        const bool homeActive = workflowStack_ && workflowStack_->currentWidget() == workbenchPage_;
        const bool showWorkspaceBar = homeActive && !message.isEmpty();
        statusBar()->setMaximumHeight(showWorkspaceBar ? 26 : 0);
        statusBar()->setVisible(showWorkspaceBar);
    });

    connect(saveSessionAction_, &QAction::triggered, this, &CompareWindow::saveSession);
    connect(saveSessionAsAction_, &QAction::triggered, this, &CompareWindow::saveSessionAs);
    connect(loadSessionAction_, &QAction::triggered, this, &CompareWindow::loadSession);
    connect(lockSessionAction_, &QAction::triggered, this, &CompareWindow::lockSession);
    connect(saveWorkspaceAction_, &QAction::triggered, this, &CompareWindow::saveWorkspaceAs);
    connect(loadWorkspaceAction_, &QAction::triggered, this, &CompareWindow::loadWorkspace);
    connect(folderCompareAction_, &QAction::triggered, this, &CompareWindow::showFolderCompare);
    connect(textCompareAction_, &QAction::triggered, this, &CompareWindow::showTextCompare);
    connect(clipboardCompareAction_, &QAction::triggered, this, &CompareWindow::showClipboardCompare);
    connect(textMergeAction_, &QAction::triggered, this, &CompareWindow::showTextMerge);
    connect(binaryCompareAction_, &QAction::triggered,
            this, [this]() { openSession(QStringLiteral("binary")); });
    connect(folderMergeAction_, &QAction::triggered, this, &CompareWindow::showFolderMerge);
    connect(imageCompareAction_, &QAction::triggered, this, &CompareWindow::showImageCompare);
    connect(archiveCompareAction_, &QAction::triggered, this, &CompareWindow::showArchiveCompare);
    connect(tableCompareAction_, &QAction::triggered, this, &CompareWindow::showTableCompare);
    connect(executableCompareAction_, &QAction::triggered, this, &CompareWindow::showExecutableCompare);
    connect(mediaCompareAction_, &QAction::triggered, this, &CompareWindow::showMediaCompare);
    connect(registryCompareAction_, &QAction::triggered, this, &CompareWindow::showRegistryCompare);
    connect(workbenchAction_, &QAction::triggered, this, &CompareWindow::showWorkbench);
    connect(settingsAction, &QAction::triggered, this, &CompareWindow::showSettings);
    connect(helpAction, &QAction::triggered, this, [this]() {
        HelpDialog* dialog = new HelpDialog(HelpDialog::QuickStartPage, this);
        dialog->show();
        apptheme::applyWindowFrame(dialog, apptheme::isDark());
    });
    connect(aboutAction, &QAction::triggered, this, [this]() {
        HelpDialog* dialog = new HelpDialog(HelpDialog::SoftwareInformationPage, this);
        dialog->show();
        apptheme::applyWindowFrame(dialog, apptheme::isDark());
    });
    connect(viewRecompareAction_, &QAction::triggered, this, [this]() {
        dispatchViewAction(QStringLiteral("recompare"));
    });

    if (titleBar_) {
        titleBar_->setDark(apptheme::isDark());
    }
    syncMenus();
    showWorkbench();
    if (QCoreApplication::applicationName().compare(QLatin1String("Compare"), Qt::CaseInsensitive) == 0) {
        QSettings geoSettings(QSettings::defaultFormat(), QSettings::UserScope,
                              QStringLiteral("LiHao"), QStringLiteral("Compare"));
        const QByteArray savedGeo = geoSettings.value(QStringLiteral("mainWindow/geometry")).toByteArray();
        if (!savedGeo.isEmpty() && restoreGeometry(savedGeo)) {
            const QRect fg = frameGeometry();
            bool visibleOnScreen = false;
            for (const QScreen* scr : QGuiApplication::screens()) {
                if (scr && scr->availableGeometry().intersects(fg)) {
                    visibleOnScreen = true;
                    break;
                }
            }
            if (!visibleOnScreen) resize(1240, 820);
        }
    }
}

CompareWindow::~CompareWindow()
{
    qApp->removeEventFilter(this);
    for (const OpenSession& session : sessions_) {
        if (session.page) {
            disconnect(session.page, 0, this, 0);
        }
    }
    if (workbenchPage_) {
        if (workflowStack_) {
            workflowStack_->removeWidget(workbenchPage_);
        }
        delete workbenchPage_;
        workbenchPage_ = 0;
    }
}

void CompareWindow::dragEnterEvent(QDragEnterEvent* event)
{
    auto* textPage = textPageContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr);
    if (textPage && textPage->isComparisonRunning()) {
        event->ignore();
        textPage->setDropStatus(dropBusyText());
        return;
    }
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        return;
    }
    event->ignore();
}

void CompareWindow::dragMoveEvent(QDragMoveEvent* event)
{
    auto* textPage = textPageContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr);
    if (textPage && textPage->isComparisonRunning()) {
        event->ignore();
        textPage->setDropStatus(dropBusyText());
        return;
    }
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        return;
    }
    event->ignore();
}

void CompareWindow::dropEvent(QDropEvent* event)
{
    if (!event->mimeData()->hasUrls()) {
        event->ignore();
        return;
    }
    auto* textPage = textPageContract(workflowStack_ ? workflowStack_->currentWidget() : nullptr);
    if (textPage && textPage->isComparisonRunning()) {
        event->ignore();
        textPage->setDropStatus(dropBusyText());
        return;
    }
    QVariantList urls;
    for (const QUrl& url : event->mimeData()->urls()) {
        urls.append(QVariant::fromValue(url));
    }
    event->acceptProposedAction();
    handleDrop(urls, this, event->position());
}

bool CompareWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == sessionTabs_ && event) {
        if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                tabTearIndex_ = sessionTabs_->tabAt(me->position().toPoint());
                tabTearPressPos_ = me->globalPosition().toPoint();
                tabTearDragging_ = (tabTearIndex_ >= 0);
            }
        } else if (event->type() == QEvent::MouseMove && tabTearDragging_) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (!(me->buttons() & Qt::LeftButton)) {
                tabTearDragging_ = false;
            } else {
                const QPoint gp = me->globalPosition().toPoint();
                const QRect barGlobal(sessionTabs_->mapToGlobal(QPoint(0, 0)), sessionTabs_->size());
                if (gp.y() > barGlobal.bottom() + 36 || gp.y() < barGlobal.top() - 36) {
                    const int idx = tabTearIndex_;
                    tabTearDragging_ = false;
                    tabTearIndex_ = -1;
                    detachSessionToNewWindow(idx, gp);
                    return true;
                }
            }
        } else if (event->type() == QEvent::MouseButtonRelease) {
            tabTearDragging_ = false;
            tabTearIndex_ = -1;
        }
    }
    QWidget* target = qobject_cast<QWidget*>(watched);
    if (!target || !event) {
        return QMainWindow::eventFilter(watched, event);
    }
    QWidget* owner = target;
    while (owner && owner != this) {
        owner = owner->parentWidget();
    }
    if (owner != this) {
        return QMainWindow::eventFilter(watched, event);
    }

    auto* textPage = textDropPage(target, this);
    if (!textPage && workflowStack_) {
        textPage = textPageContract(workflowStack_->currentWidget());
    }
    const bool textComparisonRunning = textPage && textPage->isComparisonRunning();

    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove ||
        event->type() == QEvent::Drop) {
        QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        auto* drop = static_cast<QDropEvent*>(event);
        if (drop->mimeData()->hasUrls()) {
            if (auto* binary = qobject_cast<BinaryComparePage*>(current); binary && binary->rejectBusyDrop()) {
                drop->ignore();
                return true;
            }
            if (auto* folder = qobject_cast<FolderCompareDialog*>(current); folder && folder->rejectBusyDrop()) {
                drop->ignore();
                return true;
            }
            if (auto* table = qobject_cast<TableCompareDialog*>(current); table && table->rejectBusyDrop()) {
                drop->ignore();
                return true;
            }
            if (auto* image = qobject_cast<ImageCompareDialog*>(current); image && image->rejectBusyDrop()) {
                drop->ignore();
                return true;
            }
            if (auto* archive = qobject_cast<ArchiveCompareDialog*>(current); archive && archive->rejectBusyDrop()) {
                drop->ignore();
                return true;
            }
            if (auto* executable = qobject_cast<ExecutableCompareDialog*>(current); executable && executable->rejectBusyDrop()) {
                drop->ignore();
                return true;
            }
            if (auto* media = qobject_cast<MediaCompareDialog*>(current); media && media->rejectBusyDrop()) {
                drop->ignore();
                return true;
            }
            if (auto* registry = qobject_cast<RegistryCompareDialog*>(current); registry && registry->rejectBusyDrop()) {
                drop->ignore();
                return true;
            }
            if (auto* textMerge = qobject_cast<TextMergeDialog*>(current); textMerge && textMerge->rejectBusyDrop()) {
                drop->ignore();
                return true;
            }
        }
    }

    if (event->type() == QEvent::DragEnter) {
        QDragEnterEvent* drag = static_cast<QDragEnterEvent*>(event);
        if (drag->mimeData()->hasUrls()) {
            if (textComparisonRunning) {
                drag->ignore();
                textPage->setDropStatus(dropBusyText());
                return true;
            }
            drag->acceptProposedAction();
            showStatus(text("可以在当前页面释放本地文件或文件夹。"));
            return true;
        }
    } else if (event->type() == QEvent::DragMove) {
        QDragMoveEvent* drag = static_cast<QDragMoveEvent*>(event);
        if (drag->mimeData()->hasUrls()) {
            if (textComparisonRunning) {
                drag->ignore();
                textPage->setDropStatus(dropBusyText());
                return true;
            }
            drag->acceptProposedAction();
            showStatus(text("松开以载入比较输入。"));
            return true;
        }
    } else if (event->type() == QEvent::Drop) {
        QDropEvent* drop = static_cast<QDropEvent*>(event);
        if (drop->mimeData()->hasUrls()) {
            if (textComparisonRunning) {
                drop->ignore();
                textPage->setDropStatus(dropBusyText());
                return true;
            }
            QVariantList urls;
            for (const QUrl& url : drop->mimeData()->urls()) {
                urls.append(QVariant::fromValue(url));
            }
            handleDrop(urls, target, drop->position());
            drop->acceptProposedAction();
            return true;
        }
    } else if (event->type() == QEvent::DragLeave) {
        clearStatus();
    }
    return QMainWindow::eventFilter(watched, event);
}

void CompareWindow::closeEvent(QCloseEvent* event)
{
    if (hasRunningTask()) {
        if (!closePending_) {
            const QMessageBox::StandardButton choice = QMessageBox::question(
                this, text("比较仍在进行"),
                text("当前比较尚未完成，关闭窗口将停止当前比较。要继续比较吗？"),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
            if (choice == QMessageBox::Yes) {
                event->ignore();
                return;
            }
            closePending_ = true;
        }
        cancelTasks();
        event->ignore();
        QTimer::singleShot(100, this, &CompareWindow::finishClose);
        return;
    }
    closePending_ = false;
    captureSessionState(activeSessionIndex());
    int dirtyCount = 0;
    bool hasUnsavedEdits = false;
    for (const OpenSession& session : sessions_) {
        const bool contentDirty = pageHasUnsavedEdits(session);
        if (contentDirty) {
            hasUnsavedEdits = true;
        }
        if (session.dirty || contentDirty) {
            ++dirtyCount;
        }
    }
    if (hasUnsavedEdits) {
        QMessageBox box(QMessageBox::Question,
                        text("关闭未保存会话"),
                        text("当前有 %1 个未保存会话（含未保存的文本或字节修改）。是否先保存再关闭？")
                            .arg(qMax(1, dirtyCount)),
                        QMessageBox::Save | QMessageBox::Yes | QMessageBox::No,
                        this);
        box.setDefaultButton(QMessageBox::No);
        if (auto* btn = box.button(QMessageBox::Save)) btn->setText(text("保存并关闭"));
        if (auto* btn = box.button(QMessageBox::Yes)) btn->setText(text("放弃并关闭"));
        if (auto* btn = box.button(QMessageBox::No)) btn->setText(text("取消"));
        const int chosen = box.exec();
        if (chosen == QMessageBox::No) {
            event->ignore();
            return;
        }
        if (chosen == QMessageBox::Save) {
            bool allSaved = true;
            for (const OpenSession& session : sessions_) {
                if (!session.page) continue;
                if (session.workflowId == QLatin1String("text")) {
                    auto* td = static_cast<TextCompareDialog*>(session.page);
                    if (td->hasUnsavedChanges() && !td->saveDirty()) allSaved = false;
                } else if (session.workflowId == QLatin1String("merge")) {
                    auto* md = static_cast<TextMergeDialog*>(session.page);
                    if (md->hasUnsavedChanges() && !md->saveResult()) allSaved = false;
                } else if (auto* bin = qobject_cast<BinaryComparePage*>(session.page)) {
                    if (bin->hasUnsavedEdits() && !bin->saveAllEdits()) allSaved = false;
                }
            }
            if (!allSaved) {
                event->ignore();
                return;
            }
        }
    } else if (dirtyCount > 0
               && QMessageBox::question(
                      this,
                      text("关闭未保存会话"),
                      text("当前有 %1 个未保存会话（参数或文本修改）。关闭并放弃这些修改吗？")
                          .arg(dirtyCount),
                      QMessageBox::Yes | QMessageBox::No,
                      QMessageBox::No) != QMessageBox::Yes) {
        event->ignore();
        return;
    }
    if (QCoreApplication::applicationName().compare(QLatin1String("Compare"), Qt::CaseInsensitive) == 0) {
        QSettings geoSettings(QSettings::defaultFormat(), QSettings::UserScope,
                              QStringLiteral("LiHao"), QStringLiteral("Compare"));
        geoSettings.setValue(QStringLiteral("mainWindow/geometry"), saveGeometry());
    }
    saveAutoSession();
    QMainWindow::closeEvent(event);
}

void CompareWindow::cancelTasks()
{
    for (const OpenSession& session : sessions_) {
        if (!taskRunning(session) || !session.page) {
            continue;
        }
        if (auto* wfPage = dynamic_cast<IWorkflowPage*>(session.page)) {
            wfPage->requestCancel();
            continue;
        }
        bool actionTriggered = false;
        const QList<QAction*> actions = session.page->findChildren<QAction*>();
        for (QAction* action : actions) {
            if (action->objectName().endsWith(QStringLiteral("CancelButtonMenuAction"))
                && action->isEnabled()) {
                action->trigger();
                actionTriggered = true;
                break;
            }
        }
        if (!actionTriggered) {
            const QList<QPushButton*> buttons = session.page->findChildren<QPushButton*>();
            for (QPushButton* button : buttons) {
                if (button->objectName().endsWith(QStringLiteral("CancelButton"))
                    && button->isEnabled()) {
                    button->click();
                    break;
                }
            }
        }
    }
}

void CompareWindow::finishClose()
{
    if (!closePending_) {
        return;
    }
    if (hasRunningTask()) {
        cancelTasks();
        QTimer::singleShot(100, this, &CompareWindow::finishClose);
        return;
    }
    close();
}

QStringList CompareWindow::rememberedSessionPaths() const
{
    QSettings settings = compareSettings();
    QStringList paths = settings.value(QStringLiteral("home/savedSessionPaths")).toStringList();
    QStringList uniquePaths;
    for (const QString& path : paths) {
        const QString normalized = QDir::toNativeSeparators(path.trimmed());
        if (!normalized.isEmpty() && !uniquePaths.contains(normalized)) {
            uniquePaths.append(normalized);
        }
        if (uniquePaths.size() == kHomeSessionLimit) {
            break;
        }
    }
    return uniquePaths;
}

void CompareWindow::rememberSession(const QString& path)
{
    const QString normalized = QDir::toNativeSeparators(path.trimmed());
    if (normalized.isEmpty()) {
        return;
    }

    QStringList paths = rememberedSessionPaths();
    paths.removeAll(normalized);
    paths.prepend(normalized);
    while (paths.size() > kHomeSessionLimit) {
        paths.removeLast();
    }

    QSettings settings = compareSettings();
    settings.setValue(QStringLiteral("home/savedSessionPaths"), paths);
    settings.sync();
    emit homeListsChanged();
}

void CompareWindow::forgetSession(const QString& path)
{
    const QString normalized = QDir::toNativeSeparators(path.trimmed());
    QStringList paths = rememberedSessionPaths();
    paths.removeAll(normalized);
    QSettings settings = compareSettings();
    settings.setValue(QStringLiteral("home/savedSessionPaths"), paths);
    settings.sync();
    emit homeListsChanged();
}

BinaryComparePage* CompareWindow::activeBinaryPage() const
{
    return workflowStack_
        ? qobject_cast<BinaryComparePage*>(workflowStack_->currentWidget())
        : nullptr;
}

BinaryComparePage* CompareWindow::ensureBinaryPage()
{
    if (auto* bin = activeBinaryPage()) {
        return bin;
    }
    openSession(QStringLiteral("binary"));
    return activeBinaryPage();
}

bool CompareWindow::currentBinarySession(bincompare::CompareSession* session) const
{
    if (!session) {
        return false;
    }
    if (auto* active = activeBinaryPage()) {
        return active->currentCompareSession(session);
    }
    for (int i = sessions_.size() - 1; i >= 0; --i) {
        if (auto* bin = qobject_cast<BinaryComparePage*>(sessions_.at(i).page)) {
            if (bin->currentCompareSession(session)) {
                return true;
            }
        }
    }
    return false;
}

bool CompareWindow::autoSavedSession(bincompare::CompareSession* session) const
{
    if (!session) {
        return false;
    }

    QSettings settings = compareSettings();
    if (!settings.value(QStringLiteral("home/autoSession/enabled"), false).toBool()) {
        return false;
    }

    bincompare::CompareSession loaded;
    loaded.leftPath = settings.value(QStringLiteral("home/autoSession/leftPath")).toString();
    loaded.rightPath = settings.value(QStringLiteral("home/autoSession/rightPath")).toString();
    if (loaded.leftPath.trimmed().isEmpty() || loaded.rightPath.trimmed().isEmpty()
        || !readSetting64(&settings,
                               QStringLiteral("home/autoSession/startOffsetA"),
                               &loaded.startOffsetA)
        || !readSetting64(&settings,
                               QStringLiteral("home/autoSession/startOffsetB"),
                               &loaded.startOffsetB)
        || !readSetting64(&settings,
                               QStringLiteral("home/autoSession/compareLength"),
                               &loaded.compareLength)
        || !readSetting64(&settings,
                               QStringLiteral("home/autoSession/maxDifferences"),
                               &loaded.maxDifferences)) {
        return false;
    }

    loaded.lineBytes = settings.value(QStringLiteral("home/autoSession/lineBytes"), 0).toInt();
    loaded.blockSizeMb = settings.value(QStringLiteral("home/autoSession/blockSizeMb"), 0).toInt();
    loaded.showAllDifferences = settings.value(
        QStringLiteral("home/autoSession/showAllDifferences"), false).toBool();
    loaded.stopAtMaxDifferences = settings.value(
        QStringLiteral("home/autoSession/stopAtMaxDifferences"), false).toBool();
    if (loaded.lineBytes < 1 || loaded.lineBytes > 256
        || loaded.blockSizeMb < 1 || loaded.blockSizeMb > 1024
        || loaded.maxDifferences == 0) {
        return false;
    }

    const QStringList bookmarkValues = settings.value(
        QStringLiteral("home/autoSession/bookmarks")).toStringList();
    for (const QString& rawBookmark : bookmarkValues) {
        bool ok = false;
        const quint64 bookmark = rawBookmark.toULongLong(&ok, 10);
        if (ok && !rawBookmark.startsWith(QLatin1Char('-'))) {
            loaded.bookmarks.append(bookmark);
        }
    }
    std::sort(loaded.bookmarks.begin(), loaded.bookmarks.end());
    loaded.bookmarks.erase(std::unique(loaded.bookmarks.begin(), loaded.bookmarks.end()),
                           loaded.bookmarks.end());

    *session = loaded;
    return true;
}

bool CompareWindow::readWorkflowSessionFile(
    const QString& path,
    bincompare::WorkflowSession* session,
    bool* legacy,
    QString* error) const
{
    if (!session || !legacy) {
        if (error) *error = text("会话输出参数无效。");
        return false;
    }

    QString workflowError;
    if (bincompare::loadWorkflowSession(path, session, &workflowError)) {
        *legacy = false;
        return true;
    }

    bincompare::CompareSession binarySession;
    QString binaryError;
    if (bincompare::loadCompareSession(path, &binarySession, &binaryError)) {
        session->sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
        session->workflowId = QStringLiteral("binary");
        const QFileInfo info(path);
        session->title = info.completeBaseName().isEmpty()
            ? text("二进制比较") : info.completeBaseName();
        session->state = legacyBinaryState(binarySession);
        session->locked = false;
        *legacy = true;
        return true;
    }

    if (error) {
        *error = workflowError + text("；旧版二进制会话检查：") + binaryError;
    }
    return false;
}

QVariantMap CompareWindow::sessionEntry(const bincompare::CompareSession& session,
                                        const QString& title,
                                        const QString& path,
                                        bool available,
                                        int sourceIndex) const
{
    QVariantMap entry;
    entry.insert(QStringLiteral("title"), title);
    entry.insert(QStringLiteral("subtitle"),
                 compactPathName(session.leftPath)
                     + text("  ↔  ")
                     + compactPathName(session.rightPath));
    entry.insert(QStringLiteral("leftPath"), QDir::toNativeSeparators(session.leftPath));
    entry.insert(QStringLiteral("rightPath"), QDir::toNativeSeparators(session.rightPath));
    entry.insert(QStringLiteral("path"), path);
    entry.insert(QStringLiteral("type"), text("二进制比较"));
    entry.insert(QStringLiteral("available"), available);
    entry.insert(QStringLiteral("locked"), false);
    entry.insert(QStringLiteral("legacy"), !path.isEmpty());
    entry.insert(QStringLiteral("sourceIndex"), sourceIndex);
    return entry;
}

QVariantMap CompareWindow::workflowSessionEntry(
    const bincompare::WorkflowSession& session,
    const QString& path,
    bool available,
    int sourceIndex) const
{
    const QStringList paths = visibleSessionPaths(session.workflowId, session.state);
    QVariantMap entry;
    entry.insert(QStringLiteral("title"), session.title);
    entry.insert(QStringLiteral("subtitle"),
                 compactPathName(paths.value(0)) + text("  ↔  ")
                     + compactPathName(paths.value(1)));
    entry.insert(QStringLiteral("leftPath"),
                 QDir::toNativeSeparators(paths.value(0)));
    entry.insert(QStringLiteral("rightPath"),
                 QDir::toNativeSeparators(paths.value(1)));
    entry.insert(QStringLiteral("path"), path);
    entry.insert(QStringLiteral("type"), workflowTitle(session.workflowId));
    entry.insert(QStringLiteral("available"), available);
    entry.insert(QStringLiteral("locked"), session.locked);
    entry.insert(QStringLiteral("legacy"), false);
    entry.insert(QStringLiteral("sourceIndex"), sourceIndex);
    return entry;
}

QVariantList CompareWindow::savedSessionEntries() const
{
    QVariantList entries;
    const QStringList paths = rememberedSessionPaths();
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope,
                       QStringLiteral("LiHao"), QStringLiteral("Compare"));
    const auto folderFor = [&settings](const QString& path) -> QString {
        const QString key = QStringLiteral("savedSessionFolders/")
            + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex());
        const QString f = settings.value(key).toString().trimmed();
        return f.isEmpty() ? QString::fromUtf8("默认") : f;
    };
    for (int index = 0; index < paths.size(); ++index) {
        const QString path = paths.at(index);
        const QString folder = folderFor(path);
        bincompare::WorkflowSession workflowSession;
        QString workflowError;
        if (bincompare::loadWorkflowSession(path,
                                            &workflowSession,
                                            &workflowError)) {
            QVariantMap m = workflowSessionEntry(workflowSession, path, true, index);
            m.insert(QStringLiteral("folder"), folder);
            entries.append(m);
            continue;
        }

        bincompare::CompareSession session;
        QString legacyError;
        const bool loaded = bincompare::loadCompareSession(
            path, &session, &legacyError);
        const QFileInfo info(path);
        const QString title = info.completeBaseName().isEmpty()
            ? info.fileName()
            : info.completeBaseName();
        if (loaded) {
            QVariantMap m = sessionEntry(session, title, path, true, index);
            m.insert(QStringLiteral("folder"), folder);
            entries.append(m);
        } else {
            QVariantMap entry;
            entry.insert(QStringLiteral("title"), title.isEmpty() ? path : title);
            entry.insert(QStringLiteral("subtitle"), text("会话文件不可用或格式不受支持"));
            entry.insert(QStringLiteral("path"), path);
            entry.insert(QStringLiteral("type"), text("二进制比较"));
            entry.insert(QStringLiteral("available"), false);
            entry.insert(QStringLiteral("locked"), false);
            entry.insert(QStringLiteral("legacy"), false);
            entry.insert(QStringLiteral("sourceIndex"), index);
            entry.insert(QStringLiteral("folder"), folder);
            entries.append(entry);
        }
    }
    return entries;
}

QVariantList CompareWindow::savedEntries() const
{
    QVariantList entries;
    bincompare::CompareSession session;
    if (autoSavedSession(&session)) {
        entries.append(sessionEntry(
            session, text("上次二进制比较"), QString(), true, 0));
    }
    return entries;
}

bool CompareWindow::applyBinarySession(const bincompare::CompareSession& session,
                                       const QString& statusText)
{
    BinaryComparePage* bin = activeBinaryPage();
    if (!bin || bin->busy() || bin->hasUnsavedEdits()
        || !bin->leftPath().isEmpty() || !bin->rightPath().isEmpty()) {
        openSession(QStringLiteral("binary"));
        bin = activeBinaryPage();
    }
    if (!bin) return false;
    return bin->applyCompareSession(session, statusText);
}

void CompareWindow::saveAutoSession()
{
    bincompare::CompareSession session;
    if (!currentBinarySession(&session)) {
        return;
    }

    QStringList bookmarkValues;
    for (int i = 0; i < session.bookmarks.size(); ++i) {
        bookmarkValues.append(QString::number(session.bookmarks.at(i)));
    }

    QSettings settings = compareSettings();
    settings.setValue(QStringLiteral("home/autoSession/enabled"), true);
    settings.setValue(QStringLiteral("home/autoSession/leftPath"), session.leftPath);
    settings.setValue(QStringLiteral("home/autoSession/rightPath"), session.rightPath);
    settings.setValue(QStringLiteral("home/autoSession/startOffsetA"),
                      QString::number(session.startOffsetA));
    settings.setValue(QStringLiteral("home/autoSession/startOffsetB"),
                      QString::number(session.startOffsetB));
    settings.setValue(QStringLiteral("home/autoSession/compareLength"),
                      QString::number(session.compareLength));
    settings.setValue(QStringLiteral("home/autoSession/lineBytes"), session.lineBytes);
    settings.setValue(QStringLiteral("home/autoSession/blockSizeMb"), session.blockSizeMb);
    settings.setValue(QStringLiteral("home/autoSession/maxDifferences"),
                      QString::number(session.maxDifferences));
    settings.setValue(QStringLiteral("home/autoSession/showAllDifferences"),
                      session.showAllDifferences);
    settings.setValue(QStringLiteral("home/autoSession/stopAtMaxDifferences"),
                      session.stopAtMaxDifferences);
    settings.setValue(QStringLiteral("home/autoSession/bookmarks"), bookmarkValues);
    settings.sync();
    emit homeListsChanged();
}

void CompareWindow::launchWorkflow(const QString& workflowId)
{
    if (workflowId == QLatin1String("binary")) {
        openSession(QStringLiteral("binary"));
    } else if (workflowId == QLatin1String("folder")) {
        showFolderCompare();
    } else if (workflowId == QLatin1String("foldersync")) {
        openSession(QStringLiteral("foldersync"));
    } else if (workflowId == QLatin1String("text")) {
        showTextCompare();
    } else if (workflowId == QLatin1String("clipboard")) {
        showClipboardCompare();
    } else if (workflowId == QLatin1String("merge")) {
        showTextMerge();
    } else if (workflowId == QLatin1String("foldermerge")) {
        showFolderMerge();
    } else if (workflowId == QLatin1String("image")) {
        showImageCompare();
    } else if (workflowId == QLatin1String("archive")) {
        showArchiveCompare();
    } else if (workflowId == QLatin1String("table")) {
        showTableCompare();
    } else if (workflowId == QLatin1String("executable")) {
        showExecutableCompare();
    } else if (workflowId == QLatin1String("media")) {
        showMediaCompare();
    } else if (workflowId == QLatin1String("registry")) {
        showRegistryCompare();
    } else if (workflowId == QLatin1String("help")) {
        HelpDialog* dialog = new HelpDialog(HelpDialog::QuickStartPage, this);
        dialog->show();
        apptheme::applyWindowFrame(dialog, apptheme::isDark());
    } else if (workflowId == QLatin1String("about")) {
        HelpDialog* dialog = new HelpDialog(HelpDialog::SoftwareInformationPage, this);
        dialog->show();
        apptheme::applyWindowFrame(dialog, apptheme::isDark());
    } else if (workflowId == QLatin1String("settings")) {
        showSettings();
    }
}

void CompareWindow::openHomeSession(const QString& group, int index)
{
    if (group == QLatin1String("saved")) {
        const QStringList paths = rememberedSessionPaths();
        if (index < 0 || index >= paths.size()) {
            return;
        }
        const QString path = paths.at(index);
        QString error;
        if (!loadSessionFile(path, &error)) {
            QMessageBox::warning(this, text("载入失败"), error);
        }
        return;
    }

    if (group == QLatin1String("auto") && index == 0) {
        bincompare::CompareSession session;
        if (!autoSavedSession(&session)) {
            return;
        }
        applyBinarySession(session, text("已从主页恢复上次二进制比较，请按 F5 开始比较。"));
    }
}

void CompareWindow::editHomeSession(const QString& group, int index)
{
    if (group != QLatin1String("saved")) {
        return;
    }

    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) {
        return;
    }
    const QString path = paths.at(index);
    QString error;
    if (!loadSessionFile(path, &error)) {
        QMessageBox::warning(this, text("载入失败"), error);
    }
}

bool CompareWindow::renameSavedSession(int index,
                                       const QString& title,
                                       QString* error)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) {
        if (error) *error = text("保存会话索引无效。");
        return false;
    }
    const QString trimmedTitle = title.trimmed();
    if (trimmedTitle.isEmpty() || trimmedTitle.size() > 128) {
        if (error) *error = text("会话名称不能为空且不能超过 128 个字符。");
        return false;
    }

    bincompare::WorkflowSession session;
    QString loadError;
    if (!bincompare::loadWorkflowSession(paths.at(index), &session, &loadError)) {
        if (error) {
            *error = text("旧版或损坏的会话不能直接重命名；请先打开并另存为新版会话。");
        }
        return false;
    }
    if (session.locked) {
        if (error) *error = text("会话已锁定，不能重命名；请先解锁。");
        return false;
    }
    session.title = trimmedTitle;
    if (!bincompare::saveWorkflowSession(paths.at(index), session, error)) {
        return false;
    }
    for (int openIndex = 0; openIndex < sessions_.size(); ++openIndex) {
        if (sessions_.at(openIndex).savedPath == paths.at(index)) {
            sessions_[openIndex].title = trimmedTitle;
            updateSessionTab(openIndex);
        }
    }
    emit homeListsChanged();
    return true;
}

bool CompareWindow::removeSavedSession(int index, QString* error)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) {
        if (error) *error = text("保存会话索引无效。");
        return false;
    }
    bincompare::WorkflowSession session;
    QString loadError;
    if (bincompare::loadWorkflowSession(paths.at(index), &session, &loadError)
        && session.locked) {
        if (error) *error = text("会话已锁定，不能删除保存记录；请先解锁。");
        return false;
    }
    forgetSession(paths.at(index));
    return true;
}

bool CompareWindow::lockSaved(int index,
                                          bool locked,
                                          QString* error)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) {
        if (error) *error = text("保存会话索引无效。");
        return false;
    }
    bincompare::WorkflowSession session;
    QString loadError;
    if (!bincompare::loadWorkflowSession(paths.at(index), &session, &loadError)) {
        if (error) {
            *error = text("旧版或损坏的会话不能锁定；请先打开并另存为新版会话。");
        }
        return false;
    }
    session.locked = locked;
    if (!bincompare::saveWorkflowSession(paths.at(index), session, error)) {
        return false;
    }
    for (int openIndex = 0; openIndex < sessions_.size(); ++openIndex) {
        if (sessions_.at(openIndex).savedPath == paths.at(index)) {
            sessions_[openIndex].locked = locked;
            updateSessionTab(openIndex);
        }
    }
    emit homeListsChanged();
    return true;
}

void CompareWindow::renameHomeSession(int index, const QString& title)
{
    QString error;
    if (!renameSavedSession(index, title, &error)) {
        QMessageBox::warning(this, text("重命名会话失败"), error);
    }
}

void CompareWindow::promptHomeSessionFolder(int index)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) return;
    const QString path = paths.at(index);
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope,
                       QStringLiteral("LiHao"), QStringLiteral("Compare"));
    const QString key = QStringLiteral("savedSessionFolders/")
        + QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex());
    const QString current = settings.value(key).toString().trimmed();
    bool ok = false;
    const QString folder = QInputDialog::getText(
        this, text("设置会话分组"),
        text("请输入分组文件夹名称（留空则归入“默认”）："),
        QLineEdit::Normal, current, &ok).trimmed();
    if (!ok) return;
    if (folder.isEmpty() || folder == text("默认")) {
        settings.remove(key);
    } else {
        settings.setValue(key, folder);
    }
    settings.sync();
    emit homeListsChanged();
}

CompareWindow* CompareWindow::openNewWindow()
{
    auto* win = new CompareWindow();
    win->setAttribute(Qt::WA_DeleteOnClose);
    const QPoint offset = pos() + QPoint(28, 28);
    win->move(offset);
    win->show();
    win->raise();
    win->activateWindow();
    return win;
}

bool CompareWindow::detachSessionToNewWindow(int index, const QPoint& globalPos)
{
    if (index < 0 || index >= sessions_.size()) return false;
    if (taskRunning(sessions_.at(index))) {
        showStatus(text("当前标签任务仍在运行，请等待结束后再移出到新窗口。"), 6000);
        return false;
    }
    captureSessionState(index);
    const OpenSession snapshot = sessions_.at(index);
    auto* win = new CompareWindow();
    win->setAttribute(Qt::WA_DeleteOnClose);
    if (!globalPos.isNull()) {
        win->move(globalPos - QPoint(120, 24));
    } else {
        win->move(pos() + QPoint(32, 32));
    }
    win->show();
    QString error;
    QWidget* newPage = win->createWorkflowPage(snapshot.workflowId);
    if (newPage) {
        win->applyWorkflowState(snapshot.workflowId, newPage, snapshot.state, &error);
        win->addSession(QUuid::createUuid().toString(QUuid::WithoutBraces),
                        snapshot.workflowId, snapshot.title, newPage,
                        snapshot.state, true, snapshot.locked, snapshot.savedPath);
    }
    win->raise();
    win->activateWindow();
    if (sessions_.size() > 1) {
        closeSession(index);
    }
    return true;
}

void CompareWindow::removeHomeSession(int index)
{
    if (QMessageBox::question(
            this,
            text("删除保存记录"),
            text("只从 Compare 的保存会话列表中移除此记录；不会删除会话文件或左右输入文件。继续吗？"),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    QString error;
    if (!removeSavedSession(index, &error)) {
        QMessageBox::warning(this, text("删除会话失败"), error);
    }
}

void CompareWindow::lockHome(int index, bool locked)
{
    QString error;
    if (!lockSaved(index, locked, &error)) {
        QMessageBox::warning(this, text("修改锁定状态失败"), error);
    }
}

void CompareWindow::showWorkbench()
{
    if (!workflowStack_ || !workbenchPage_) {
        return;
    }
    captureSessionState(activeSessionIndex());
    activeSessionId_.clear();
    if (sessionTabs_) {
        synchronizingSessionTabs_ = true;
        sessionTabs_->setCurrentIndex(-1);
        synchronizingSessionTabs_ = false;
    }
    workflowStack_->setCurrentWidget(workbenchPage_);
    saveSessionAction_->setEnabled(false);
    saveSessionAsAction_->setEnabled(false);
    lockSessionAction_->setChecked(false);
    lockSessionAction_->setEnabled(false);
    clearStatus();
    statusBar()->clearMessage();
    statusBar()->hide();
    syncMenus();
    setWindowTitle(text("主页 - Compare 对比大师"));
}

QString CompareWindow::workflowTitle(const QString& workflowId) const
{
    if (workflowId == QLatin1String("binary")) return text("二进制比较");
    if (workflowId == QLatin1String("folder")) return text("文件夹比较");
    if (workflowId == QLatin1String("foldersync")) return text("文件夹同步");
    if (workflowId == QLatin1String("text")) return text("文本比较");
    if (workflowId == QLatin1String("merge")) return text("三方文本合并");
    if (workflowId == QLatin1String("foldermerge")) return text("三方文件夹合并");
    if (workflowId == QLatin1String("image")) return text("图像比较");
    if (workflowId == QLatin1String("archive")) return text("压缩包比较");
    if (workflowId == QLatin1String("table")) return text("表格比较");
    if (workflowId == QLatin1String("executable")) return text("EXE / DLL 信息比较");
    if (workflowId == QLatin1String("media")) return text("媒体标签比较");
    if (workflowId == QLatin1String("registry")) return text("注册表比较");
    return QString();
}

QString CompareWindow::nextSessionTitle(const QString& workflowId) const
{
    const QString base = workflowTitle(workflowId);
    QSet<QString> existingTitles;
    for (const OpenSession& session : sessions_) {
        if (session.workflowId == workflowId) {
            existingTitles.insert(session.title);
        }
    }
    if (!existingTitles.contains(base)) {
        return base;
    }
    for (int number = 2; ; ++number) {
        const QString candidate = base + text(" (")
            + QString::number(number) + text(")");
        if (!existingTitles.contains(candidate)) {
            return candidate;
        }
    }
}

int CompareWindow::sessionIndex(const QString& sessionId) const
{
    for (int index = 0; index < sessions_.size(); ++index) {
        if (sessions_.at(index).sessionId == sessionId) {
            return index;
        }
    }
    return -1;
}

int CompareWindow::activeSessionIndex() const
{
    return sessionIndex(activeSessionId_);
}

void CompareWindow::openSession(const QString& workflowId)
{
    if (!bincompare::supportsWorkspace(workflowId)) {
        return;
    }
    if (sessions_.size() >= kMaximumOpenSessions) {
        QMessageBox::warning(this,
                             text("无法新建会话"),
                             text("当前工作区最多只能打开 64 个会话。"));
        return;
    }

    QWidget* page = createWorkflowPage(workflowId);
    if (!page) {
        return;
    }

    const QString sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    addSession(sessionId,
               workflowId,
               nextSessionTitle(workflowId),
               page,
               workflowState(workflowId, page),
               true);
}

void CompareWindow::addSession(const QString& sessionId,
                               const QString& workflowId,
                               const QString& title,
                               QWidget* page,
                               const QJsonObject& state,
                               bool activate,
                               bool locked,
                               const QString& savedPath)
{
    if (!sessionTabs_ || !workflowStack_ || !page) {
        return;
    }

    page->setObjectName(workflowId + QStringLiteral("WorkflowPage"));
    page->setAttribute(Qt::WA_DeleteOnClose, false);
    if (page->isWindow()) {
        page->setWindowFlags(Qt::Widget);
    }
    page->setMinimumSize(0, 0);
    const QList<QTabBar*> embeddedTabs = page->findChildren<QTabBar*>(
        QStringLiteral("sessionTabs"));
    for (QTabBar* embeddedTab : embeddedTabs) {
        embeddedTab->setObjectName(QStringLiteral("embeddedSessionTitle"));
        embeddedTab->hide();
    }
    if (QWidget* nestedTitleBar = page->findChild<QWidget*>(
            QStringLiteral("textCustomTitleBar"))) {
        nestedTitleBar->hide();
    }
    for (QMenuBar* nestedMenuBar : page->findChildren<QMenuBar*>(
             QStringLiteral("sessionMenuBar"))) {
        nestedMenuBar->hide();
    }
    workflowux::embedShell(page);
    if (workflowStack_->indexOf(page) < 0) {
        workflowStack_->addWidget(page);
    }

    OpenSession session;
    session.sessionId = sessionId;
    session.workflowId = workflowId;
    session.title = title;
    session.page = page;
    session.state = state;
    session.baselineState = state;
    session.savedPath = savedPath;
    session.locked = locked;
    session.dirty = false;
    sessions_.append(session);
    if (workflowId == QLatin1String("text")) {
        if (workflowux::TextPageContract* textPage = textPageContract(page)) {
            textPage->setSession(sessionId);
        }
    }
    trackDirty(sessionId, workflowId, page);

    synchronizingSessionTabs_ = true;
    const int tabIndex = sessionTabs_->addTab(title);
    sessionTabs_->setTabData(tabIndex, sessionId);
    sessionTabs_->setTabToolTip(tabIndex, title);
    QToolButton* closeButton = new QToolButton(sessionTabs_);
    closeButton->setObjectName(QStringLiteral("sessionTabCloseButton"));
    closeButton->setIcon(apptheme::icon(apptheme::IconId::Close));
    closeButton->setIconSize(QSize(12, 12));
    closeButton->setAutoRaise(true);
    closeButton->setFocusPolicy(Qt::NoFocus);
    closeButton->setToolTip(text("关闭会话"));
    closeButton->setAccessibleName(text("关闭会话"));
    connect(closeButton, &QToolButton::clicked, this, [this, sessionId]() {
        if (!sessionTabs_) {
            return;
        }
        for (int i = 0; i < sessionTabs_->count(); ++i) {
            if (sessionTabs_->tabData(i).toString() == sessionId) {
                emit sessionTabs_->tabCloseRequested(i);
                return;
            }
        }
    });
    sessionTabs_->setTabButton(tabIndex, QTabBar::RightSide, closeButton);
    synchronizingSessionTabs_ = false;
    updateSessionTab(tabIndex);
    if (activate) {
        activateSession(tabIndex);
    }
}

void CompareWindow::captureSessionState(int index)
{
    if (index < 0 || index >= sessions_.size()) {
        return;
    }
    OpenSession& session = sessions_[index];
    QWidget* focus = QApplication::focusWidget();
    if (focus && (focus == session.page || session.page->isAncestorOf(focus))
        && !focus->objectName().isEmpty()) {
        session.focusObjectName = focus->objectName();
    }
    session.state = workflowState(session.workflowId, session.page);
    session.dirty = session.state != session.baselineState;
    updateSessionTab(index);
}

void CompareWindow::trackDirty(const QString& sessionId,
                                                const QString& workflowId,
                                                QWidget* page)
{
    if (!page || page->property("sessionDirtyTrackingInstalled").toBool()) {
        return;
    }
    page->setProperty("sessionDirtyTrackingInstalled", true);
    const auto targetSessionId = [sessionId]() {
        return sessionId;
    };

    if (auto* folder = qobject_cast<FolderCompareDialog*>(page)) {
        connect(folder, &FolderCompareDialog::inputsChanged, this, [this, sessionId]() {
            setSessionDirty(sessionId);
        });
        connect(folder, &FolderCompareDialog::busyChanged, this, [this, sessionId, folder]() {
            const int index = sessionIndex(sessionId);
            if (index < 0) return;
            updateSessionTab(index);
            if (index == activeSessionIndex()) setViewActions(QStringLiteral("folder"), folder);
        });
        connect(folder, &FolderCompareDialog::resultsReset, this, [this, sessionId, folder]() {
            detachChildren(sessionId, folder);
        });
        return;
    }

    if (auto* table = qobject_cast<TableCompareDialog*>(page)) {
        connect(table, &TableCompareDialog::inputsChanged, this, [this, sessionId]() {
            setSessionDirty(sessionId);
        });
        connect(table, &TableCompareDialog::busyChanged, this, [this, sessionId, table]() {
            const int index = sessionIndex(sessionId);
            if (index < 0) return;
            updateSessionTab(index);
            if (index == activeSessionIndex()) setViewActions(QStringLiteral("table"), table);
        });
        return;
    }

    if (auto* typedPage = qobject_cast<ImageCompareDialog*>(page)) {
        connect(typedPage, &ImageCompareDialog::inputsChanged, this, [this, sessionId]() {
            setSessionDirty(sessionId);
        });
        connect(typedPage, &ImageCompareDialog::busyChanged, this, [this, sessionId, typedPage]() {
            const int index = sessionIndex(sessionId);
            if (index < 0) return;
            updateSessionTab(index);
            if (index == activeSessionIndex()) setViewActions(QStringLiteral("image"), typedPage);
        });
        return;
    }

    if (auto* typedPage = qobject_cast<ArchiveCompareDialog*>(page)) {
        connect(typedPage, &ArchiveCompareDialog::inputsChanged, this, [this, sessionId]() {
            setSessionDirty(sessionId);
        });
        connect(typedPage, &ArchiveCompareDialog::busyChanged, this, [this, sessionId, typedPage]() {
            const int index = sessionIndex(sessionId);
            if (index < 0) return;
            updateSessionTab(index);
            if (index == activeSessionIndex()) setViewActions(QStringLiteral("archive"), typedPage);
        });
        return;
    }

    if (auto* typedPage = qobject_cast<ExecutableCompareDialog*>(page)) {
        connect(typedPage, &ExecutableCompareDialog::inputsChanged, this, [this, sessionId]() {
            setSessionDirty(sessionId);
        });
        connect(typedPage, &ExecutableCompareDialog::busyChanged, this, [this, sessionId, typedPage]() {
            const int index = sessionIndex(sessionId);
            if (index < 0) return;
            updateSessionTab(index);
            if (index == activeSessionIndex()) setViewActions(QStringLiteral("executable"), typedPage);
        });
        return;
    }

    if (auto* typedPage = qobject_cast<MediaCompareDialog*>(page)) {
        connect(typedPage, &MediaCompareDialog::inputsChanged, this, [this, sessionId]() {
            setSessionDirty(sessionId);
        });
        connect(typedPage, &MediaCompareDialog::busyChanged, this, [this, sessionId, typedPage]() {
            const int index = sessionIndex(sessionId);
            if (index < 0) return;
            updateSessionTab(index);
            if (index == activeSessionIndex()) setViewActions(QStringLiteral("media"), typedPage);
        });
        return;
    }

    if (auto* typedPage = qobject_cast<RegistryCompareDialog*>(page)) {
        connect(typedPage, &RegistryCompareDialog::inputsChanged, this, [this, sessionId]() {
            setSessionDirty(sessionId);
        });
        connect(typedPage, &RegistryCompareDialog::busyChanged, this, [this, sessionId, typedPage]() {
            const int index = sessionIndex(sessionId);
            if (index < 0) return;
            updateSessionTab(index);
            if (index == activeSessionIndex()) setViewActions(QStringLiteral("registry"), typedPage);
        });
        return;
    }

    if (workflowId == QLatin1String("text")) {
        TextCompareDialog* textPage = static_cast<TextCompareDialog*>(page);
        connect(textPage, &TextCompareDialog::inlineDirtyChanged,
                this, [this, targetSessionId](bool) {
            const int index = sessionIndex(targetSessionId());
            if (index >= 0) updateSessionTab(index);
        });
        connect(textPage, &TextCompareDialog::sessionStateChanged,
                this, [this, targetSessionId]() {
            setSessionDirty(targetSessionId());
        });
        connect(textPage, &TextCompareDialog::taskStateChanged,
                this, [this, targetSessionId, textPage](const QString& taskId,
                                                       const QString& sessionId,
                                                       quint64 generation,
                                                       comparetask::TaskState) {
            if (taskId.isEmpty() || sessionId.isEmpty() || generation == 0) {
                return;
            }
            const QString currentSessionId = targetSessionId();
            const int index = sessionIndex(currentSessionId);
            if (index >= 0) {
                updateSessionTab(index);
                if (index == activeSessionIndex()) {
                    setViewActions(QStringLiteral("text"), textPage);
                }
            }
        });
        connect(textPage, &TextCompareDialog::recompareAvailabilityChanged,
                this, [this, targetSessionId, textPage]() {
            const QString currentSessionId = targetSessionId();
            const int index = sessionIndex(currentSessionId);
            if (index >= 0) {
                updateSessionTab(index);
                if (index == activeSessionIndex()) {
                    setViewActions(QStringLiteral("text"), textPage);
                }
            }
        });
        return;
    }

    if (auto* mergePage = qobject_cast<TextMergeDialog*>(page)) {
        connect(mergePage, &TextMergeDialog::inputsChanged, this, [this, sessionId]() {
            setSessionDirty(sessionId);
        });
        connect(mergePage, &TextMergeDialog::busyChanged, this, [this, sessionId]() {
            const int index = sessionIndex(sessionId);
            if (index >= 0) updateSessionTab(index);
        });
        connect(mergePage, &TextMergeDialog::dirtyChanged,
                this, [this, sessionId](bool) {
            const int index = sessionIndex(sessionId);
            if (index >= 0) updateSessionTab(index);
        });
        return;
    }

    if (auto* folderMerge = qobject_cast<FolderMergeDialog*>(page)) {
        connect(folderMerge, &FolderMergeDialog::inputsChanged, this, [this, sessionId]() {
            setSessionDirty(sessionId);
        });
        connect(folderMerge, &FolderMergeDialog::busyChanged, this, [this, sessionId]() {
            const int index = sessionIndex(sessionId);
            if (index >= 0) updateSessionTab(index);
        });
        return;
    }

    if (auto* binPage = qobject_cast<BinaryComparePage*>(page)) {
        connect(binPage, &BinaryComparePage::inputsChanged, this, [this, sessionId]() {
            setSessionDirty(sessionId);
        });
        connect(binPage, &BinaryComparePage::busyChanged, this, [this, sessionId]() {
            const int index = sessionIndex(sessionId);
            if (index >= 0) updateSessionTab(index);
        });
        connect(binPage, &BinaryComparePage::dirtyChanged, this, [this, sessionId](bool) {
            const int index = sessionIndex(sessionId);
            if (index >= 0) updateSessionTab(index);
        });
        return;
    }
}

void CompareWindow::setSessionDirty(const QString& sessionId)
{
    if (restoringSessionState_ || sessionId.isEmpty()) {
        return;
    }
    const int index = sessionIndex(sessionId);
    if (index < 0) {
        return;
    }
    OpenSession& session = sessions_[index];
    session.state = workflowState(session.workflowId, session.page);
    session.dirty = session.state != session.baselineState;
    updateSessionTab(index);
}

void CompareWindow::updateSessionTab(int index)
{
    if (!sessionTabs_ || index < 0 || index >= sessions_.size()) {
        return;
    }
    const OpenSession& session = sessions_.at(index);
    const bool dirty = session.dirty || pageHasUnsavedEdits(session);
    const bool running = taskRunning(session);
    const QString label = (running ? text("[比较中] ") : QString())
        + (session.locked ? text("[锁定] ") : QString())
        + session.title + (dirty ? QStringLiteral("*") : QString());
    sessionTabs_->setTabText(index, label);
    QString tooltip = session.title
        + (running ? text("（比较中）") : QString())
        + (session.locked ? text("（已锁定）") : QString());
    if (!session.parentId.isEmpty()) {
        const int parentIdx = sessionIndex(session.parentId);
        const QString parentTitle = parentIdx >= 0
            ? sessions_.at(parentIdx).title
            : text("文件夹比较");
        tooltip += text(" — 来自 ") + parentTitle;
        if (!session.relPath.isEmpty()) {
            tooltip += text(" / ") + session.relPath;
        }
    }
    sessionTabs_->setTabToolTip(index, tooltip);
    if (index == activeSessionIndex() && lockSessionAction_) {
        saveSessionAction_->setEnabled(true);
        saveSessionAsAction_->setEnabled(true);
        lockSessionAction_->setChecked(session.locked);
        lockSessionAction_->setEnabled(!session.savedPath.isEmpty()
                                       && !taskRunning(session));
    }
}

bool CompareWindow::taskRunning(const OpenSession& session) const
{
    if (const auto* folder = qobject_cast<FolderCompareDialog*>(session.page)) return folder->busy();
    if (const auto* table = qobject_cast<TableCompareDialog*>(session.page)) return table->busy();
    if (const auto* image = qobject_cast<ImageCompareDialog*>(session.page)) return image->busy();
    if (const auto* archive = qobject_cast<ArchiveCompareDialog*>(session.page)) return archive->busy();
    if (const auto* executable = qobject_cast<ExecutableCompareDialog*>(session.page)) return executable->busy();
    if (const auto* media = qobject_cast<MediaCompareDialog*>(session.page)) return media->busy();
    if (const auto* registry = qobject_cast<RegistryCompareDialog*>(session.page)) return registry->busy();
    if (const auto* textMerge = qobject_cast<TextMergeDialog*>(session.page)) return textMerge->busy();
    if (const auto* folderMerge = qobject_cast<FolderMergeDialog*>(session.page)) return folderMerge->busy();
    if (const auto* bin = qobject_cast<BinaryComparePage*>(session.page)) return bin->busy();
    if (session.workflowId == QLatin1String("text") && session.page) {
        return static_cast<const TextCompareDialog*>(session.page)->isComparisonRunning();
    }
    if (!session.page) {
        return false;
    }
    const QList<QPushButton*> buttons = session.page->findChildren<QPushButton*>();
    for (QPushButton* button : buttons) {
        if (button->objectName().endsWith(QStringLiteral("CancelButton"))
            && button->isEnabled()) {
            return true;
        }
    }
    return false;
}

bool CompareWindow::pageHasUnsavedEdits(const OpenSession& session) const
{
    if (!session.page) {
        return false;
    }
    if (const auto* bin = qobject_cast<BinaryComparePage*>(session.page)) {
        return bin->hasUnsavedEdits();
    }
    if (session.workflowId == QLatin1String("text")) {
        return static_cast<const TextCompareDialog*>(session.page)->hasUnsavedChanges();
    }
    if (session.workflowId == QLatin1String("merge")) {
        return static_cast<const TextMergeDialog*>(session.page)->hasUnsavedChanges();
    }
    return false;
}

void CompareWindow::focusSession(OpenSession& session)
{
    QWidget* target = 0;
    if (!session.focusObjectName.isEmpty()) {
        target = session.page->findChild<QWidget*>(session.focusObjectName);
    }
    if (!target) {
        const QVector<WorkspaceControl> controls = workspaceControls(session.workflowId);
        if (!controls.isEmpty()) {
            target = session.page->findChild<QWidget*>(
                QString::fromLatin1(controls.constFirst().objectName));
        }
    }
    if (target && target->isEnabled()) {
        target->setFocus(Qt::OtherFocusReason);
    } else {
        session.page->setFocus(Qt::OtherFocusReason);
    }
}


bool CompareWindow::activateSession(int index)
{
    if (index < 0 || index >= sessions_.size()) {
        return false;
    }
    const int previousIndex = activeSessionIndex();
    if (previousIndex == index) {
        synchronizingSessionTabs_ = true;
        sessionTabs_->setCurrentIndex(index);
        synchronizingSessionTabs_ = false;
        updateSessionTab(index);
        focusSession(sessions_[index]);
        return true;
    }

    if (previousIndex >= 0
        && sessions_.at(previousIndex).workflowId == QLatin1String("text")
        && sessions_.at(previousIndex).page) {
        TextCompareDialog* previousText =
            static_cast<TextCompareDialog*>(sessions_.at(previousIndex).page);
        if (previousText->isComparisonRunning()) {
            previousText->requestCancel();
        }
    }

    captureSessionState(previousIndex);
    OpenSession& session = sessions_[index];
    activeSessionId_ = session.sessionId;
    activateWorkflowPage(session.workflowId, session.title, session.page);
    synchronizingSessionTabs_ = true;
    sessionTabs_->setCurrentIndex(index);
    synchronizingSessionTabs_ = false;
    updateSessionTab(index);
    focusSession(session);
    return true;
}

void CompareWindow::closeSession(int index)
{
    if (index < 0 || index >= sessions_.size()) {
        return;
    }
    if (index == activeSessionIndex()) {
        captureSessionState(index);
    }
    const OpenSession session = sessions_.at(index);
    if (taskRunning(session)) {
        if (auto* bin = qobject_cast<BinaryComparePage*>(session.page)) {
            bin->cancelTask();
            return;
        }
        if (auto* folder = qobject_cast<FolderCompareDialog*>(session.page)) {
            folder->cancelCompare();
            return;
        }
        if (auto* table = qobject_cast<TableCompareDialog*>(session.page)) {
            table->cancelCompare();
            return;
        }
        if (auto* image = qobject_cast<ImageCompareDialog*>(session.page)) {
            image->cancelCompare();
            return;
        }
        if (auto* archive = qobject_cast<ArchiveCompareDialog*>(session.page)) {
            archive->cancelCompare();
            return;
        }
        if (auto* executable = qobject_cast<ExecutableCompareDialog*>(session.page)) {
            executable->cancelCompare();
            return;
        }
        if (auto* media = qobject_cast<MediaCompareDialog*>(session.page)) {
            media->cancelCompare();
            return;
        }
        if (auto* registry = qobject_cast<RegistryCompareDialog*>(session.page)) {
            registry->cancelCompare();
            return;
        }
        if (auto* textMerge = qobject_cast<TextMergeDialog*>(session.page)) {
            textMerge->cancelMerge();
            return;
        }
        if (session.workflowId == QLatin1String("text") && session.page) {
            static_cast<TextCompareDialog*>(session.page)->requestCancel();
            showStatus(
                text("正在取消文本比较，取消完成后可再次关闭会话。"), 10000);
            return;
        }
        QMessageBox::warning(this,
                             text("无法关闭会话"),
                             text("请先结束当前会话中的运行任务。"));
        return;
    }
    const bool hasEdits = pageHasUnsavedEdits(session);
    if (hasEdits) {
        QMessageBox box(QMessageBox::Question,
                        text("关闭未保存会话"),
                        text("该会话包含未保存的文本或字节修改。是否先保存再关闭？"),
                        QMessageBox::Save | QMessageBox::Yes | QMessageBox::No,
                        this);
        box.setDefaultButton(QMessageBox::No);
        if (auto* btn = box.button(QMessageBox::Save)) btn->setText(text("保存并关闭"));
        if (auto* btn = box.button(QMessageBox::Yes)) btn->setText(text("放弃并关闭"));
        if (auto* btn = box.button(QMessageBox::No)) btn->setText(text("取消"));
        const int chosen = box.exec();
        if (chosen == QMessageBox::No) {
            return;
        }
        if (chosen == QMessageBox::Save) {
            bool saved = true;
            if (session.workflowId == QLatin1String("text") && session.page) {
                saved = static_cast<TextCompareDialog*>(session.page)->saveDirty();
            } else if (session.workflowId == QLatin1String("merge") && session.page) {
                saved = static_cast<TextMergeDialog*>(session.page)->saveResult();
            } else if (auto* bin = qobject_cast<BinaryComparePage*>(session.page)) {
                saved = bin->saveAllEdits();
            }
            if (!saved) {
                return;
            }
        }
    } else if (session.dirty
               && QMessageBox::question(this,
                                        text("关闭未保存会话"),
                                        text("该会话包含未保存的参数修改。关闭并放弃这些修改吗？"),
                                        QMessageBox::Yes | QMessageBox::No,
                                        QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    const bool wasActive = session.sessionId == activeSessionId_;
    sessions_.removeAt(index);
    synchronizingSessionTabs_ = true;
    sessionTabs_->removeTab(index);
    synchronizingSessionTabs_ = false;
    detachChildren(session.sessionId);
    if (session.page) {
        if (classicMenuBar_) {
            const QList<QAction*> oldActions = classicMenuBar_->actions();
            for (QAction* action : oldActions) {
                classicMenuBar_->removeAction(action);
            }
        }
        workflowStack_->removeWidget(session.page);
        delete session.page;
    }

    if (sessions_.isEmpty()) {
        showWorkbench();
        return;
    }
    if (wasActive) {
        activeSessionId_.clear();
        activateSession(index > 0 ? index - 1 : 0);
    } else {
        const int currentIndex = activeSessionIndex();
        synchronizingSessionTabs_ = true;
        sessionTabs_->setCurrentIndex(currentIndex);
        synchronizingSessionTabs_ = false;
        syncMenus();
    }
}

void CompareWindow::moveSession(int from, int to)
{
    if (synchronizingSessionTabs_ || from < 0 || to < 0
        || from >= sessions_.size() || to >= sessions_.size() || from == to) {
        return;
    }
    sessions_.move(from, to);
}

void CompareWindow::clearOpenSessions()
{
    if (classicMenuBar_) {
        const QList<QAction*> oldActions = classicMenuBar_->actions();
        for (QAction* action : oldActions) {
            classicMenuBar_->removeAction(action);
        }
    }
    for (const OpenSession& session : sessions_) {
        if (session.page) {
            workflowStack_->removeWidget(session.page);
            delete session.page;
        }
    }
    sessions_.clear();
    activeSessionId_.clear();
    synchronizingSessionTabs_ = true;
    while (sessionTabs_->count() > 0) {
        sessionTabs_->removeTab(sessionTabs_->count() - 1);
    }
    synchronizingSessionTabs_ = false;
    syncMenus();
}

QWidget* CompareWindow::createWorkflowPage(const QString& workflowId)
{
    const BinaryComparePage* curBin = activeBinaryPage();
    const QString initLeft = curBin ? curBin->leftPath() : QString();
    const QString initRight = curBin ? curBin->rightPath() : QString();

    if (workflowId == QLatin1String("binary")) {
        auto* page = new BinaryComparePage(workflowStack_, appMenus_);
        connect(page, &BinaryComparePage::autoSessionRequested,
                this, &CompareWindow::saveAutoSession);
        return page;
    }
    if (workflowId == QLatin1String("folder") || workflowId == QLatin1String("foldersync")) {
        FolderCompareDialog* page = new FolderCompareDialog(workflowStack_, appMenus_);
        if (workflowId == QLatin1String("foldersync")) {
            page->setSyncFocusedMode(true);
        }
        connect(page, &FolderCompareDialog::openFilesRequested,
                this, &CompareWindow::openFolderFiles);
        connect(page, &FolderCompareDialog::openAsTextRequested,
                this, &CompareWindow::openFolderAsText);
        return page;
    }
    if (workflowId == QLatin1String("text")) {
        TextCompareDialog* page = new TextCompareDialog(initLeft, initRight,
                                                        workflowStack_, appMenus_);
        connect(page, &TextCompareDialog::openOffsetsRequested,
                this, &CompareWindow::openTextOffsets);
        connect(page, &TextCompareDialog::openTextMergeRequested, this,
                [this](const QString& leftPath, const QString& rightPath) {
                    openSession(QStringLiteral("merge"));
                    QWidget* cur = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
                    if (auto* tm = qobject_cast<TextMergeDialog*>(cur)) {
                        tm->startTwoWayMerge(leftPath, rightPath);
                    }
                });
        return page;
    }
    if (workflowId == QLatin1String("merge")) {
        return new TextMergeDialog(QString(), initLeft, initRight,
                                   workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("foldermerge")) {
        auto* page = new FolderMergeDialog(QString(), initLeft, initRight,
                                           workflowStack_, appMenus_);
        QPointer<FolderMergeDialog> sourceMerge(page);
        connect(page, &FolderMergeDialog::openTextMergeRequested, this,
                [this, sourceMerge](const QString& basePath, const QString& leftPath,
                                    const QString& rightPath, const QString& outputPath,
                                    const QString& relPath) {
                    openSession(QStringLiteral("merge"));
                    QWidget* cur = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
                    if (auto* tm = qobject_cast<TextMergeDialog*>(cur)) {
                        if (!basePath.isEmpty()) tm->setInputPath(0, basePath);
                        if (!leftPath.isEmpty()) tm->setInputPath(1, leftPath);
                        if (!rightPath.isEmpty()) tm->setInputPath(2, rightPath);
                        if (!outputPath.isEmpty()) tm->setOutputPath(outputPath);
                        connect(tm, &TextMergeDialog::mergedFileSaved, this,
                                [this, sourceMerge, relPath](const QString& savedPath) {
                                    if (sourceMerge) {
                                        sourceMerge->markRelativePathMerged(relPath, savedPath);
                                        showStatus(text("已将合并结果回传到文件夹合并：%1").arg(relPath), 8000);
                                    }
                                });
                        if (!leftPath.isEmpty() && !rightPath.isEmpty()) {
                            tm->startMerge();
                        }
                    }
                });
        return page;
    }
    if (workflowId == QLatin1String("image")) {
        return new ImageCompareDialog(initLeft, initRight,
                                      workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("archive")) {
        ArchiveCompareDialog* page = new ArchiveCompareDialog(initLeft, initRight,
                                                              workflowStack_, appMenus_);
        connect(page, &ArchiveCompareDialog::openFilesRequested,
                this, &CompareWindow::openArchiveFiles);
        return page;
    }
    if (workflowId == QLatin1String("table")) {
        return new TableCompareDialog(initLeft, initRight,
                                      workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("executable")) {
        return new ExecutableCompareDialog(initLeft, initRight,
                                           workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("media")) {
        return new MediaCompareDialog(initLeft, initRight,
                                      workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("registry")) {
        return new RegistryCompareDialog(initLeft, initRight,
                                         workflowStack_, appMenus_);
    }
    return 0;
}

void CompareWindow::ensureNativeFrame()
{
#ifdef Q_OS_WIN
    if (!testAttribute(Qt::WA_WState_Created)
        || QGuiApplication::platformName() != QLatin1String("windows")) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (!hwnd) {
        return;
    }
    if (!nativeStyleApplied_) {
        const LONG_PTR current = GetWindowLongPtrW(hwnd, GWL_STYLE);
        const LONG_PTR wanted = current | WS_CAPTION | WS_THICKFRAME
            | WS_MAXIMIZEBOX | WS_MINIMIZEBOX | WS_SYSMENU;
        if (wanted != current) {
            SetWindowLongPtrW(hwnd, GWL_STYLE, wanted);
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                         SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE
                             | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        nativeStyleApplied_ = true;
    }
    apptheme::applyMainChrome(this, apptheme::isDark());
#endif
}

bool CompareWindow::event(QEvent* event)
{
    const bool handled = QMainWindow::event(event);
    if (event && event->type() == QEvent::WinIdChange) {
        nativeStyleApplied_ = false;
        ensureNativeFrame();
    }
    return handled;
}

void CompareWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event && event->type() == QEvent::WindowStateChange && titleBar_) {
        titleBar_->setMaximized(isMaximized());
    }
}

bool CompareWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result)
{
#ifdef Q_OS_WIN
    if (eventType == QByteArrayLiteral("windows_generic_MSG")
        && QGuiApplication::platformName() == QLatin1String("windows")
        && message && result) {
        MSG* msg = static_cast<MSG*>(message);
        if (msg->message == WM_NCCALCSIZE) {
            if (msg->wParam == TRUE) {
                auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam);
                if (IsZoomed(msg->hwnd)) {
                    HMONITOR monitor = MonitorFromWindow(msg->hwnd, MONITOR_DEFAULTTONEAREST);
                    MONITORINFO mi = {};
                    mi.cbSize = sizeof(mi);
                    if (monitor && GetMonitorInfoW(monitor, &mi)) {
                        params->rgrc[0] = mi.rcWork;
                    }
                }
            }
            *result = 0;
            return true;
        }
        if (msg->message == WM_NCHITTEST) {
            RECT wr = {};
            if (!GetWindowRect(msg->hwnd, &wr)) {
                return false;
            }
            const int x = GET_X_LPARAM(msg->lParam);
            const int y = GET_Y_LPARAM(msg->lParam);
            if (!IsZoomed(msg->hwnd)) {
                const int border = qMax(5, qRound(6.0 * devicePixelRatioF()));
                const bool onLeft = x >= wr.left && x < wr.left + border;
                const bool onRight = x <= wr.right && x > wr.right - border;
                const bool onTop = y >= wr.top && y < wr.top + border;
                const bool onBottom = y <= wr.bottom && y > wr.bottom - border;
                if (onTop && onLeft) { *result = HTTOPLEFT; return true; }
                if (onTop && onRight) { *result = HTTOPRIGHT; return true; }
                if (onBottom && onLeft) { *result = HTBOTTOMLEFT; return true; }
                if (onBottom && onRight) { *result = HTBOTTOMRIGHT; return true; }
                if (onLeft) { *result = HTLEFT; return true; }
                if (onRight) { *result = HTRIGHT; return true; }
                if (onTop) { *result = HTTOP; return true; }
                if (onBottom) { *result = HTBOTTOM; return true; }
            }
            const int physW = wr.right - wr.left;
            const int physH = wr.bottom - wr.top;
            if (titleBar_ && titleBar_->isVisible() && physW > 0 && physH > 0) {
                const int lx = qRound(double(x - wr.left) * double(width()) / double(physW));
                const int ly = qRound(double(y - wr.top) * double(height()) / double(physH));
                const QPoint barPos = titleBar_->mapFrom(this, QPoint(lx, ly));
                const TitleBar::HitZone zone = titleBar_->hitTestLocal(barPos);
                if (zone == TitleBar::HitZone::MaxButton) {
                    *result = HTMAXBUTTON;
                    return true;
                }
                if (zone == TitleBar::HitZone::Caption) {
                    *result = HTCAPTION;
                    return true;
                }
            }
            *result = HTCLIENT;
            return true;
        }
        if (msg->message == WM_NCMOUSEMOVE) {
            if (titleBar_) {
                titleBar_->setMaxHovered(msg->wParam == HTMAXBUTTON);
            }
            TRACKMOUSEEVENT tme = {};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_NONCLIENT | TME_LEAVE;
            tme.hwndTrack = msg->hwnd;
            TrackMouseEvent(&tme);
            return false;
        }
        if (msg->message == WM_NCMOUSELEAVE) {
            if (titleBar_) {
                titleBar_->setMaxHovered(false);
                titleBar_->setMaxPressed(false);
            }
            return false;
        }
        if (msg->message == WM_NCLBUTTONDOWN && msg->wParam == HTMAXBUTTON) {
            if (titleBar_) {
                titleBar_->setMaxPressed(true);
            }
            *result = 0;
            return true;
        }
        if (msg->message == WM_NCLBUTTONUP && msg->wParam == HTMAXBUTTON) {
            if (titleBar_) {
                titleBar_->setMaxPressed(false);
                titleBar_->setMaxHovered(false);
            }
            if (isMaximized()) {
                showNormal();
            } else {
                showMaximized();
            }
            *result = 0;
            return true;
        }
    }
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}

void CompareWindow::syncMenus()
{
    if (!classicMenuBar_) {
        return;
    }
    const auto hasVisibleAction = [](auto& self, const QMenu* menu) -> bool {
        if (!menu) return false;
        for (QAction* act : menu->actions()) {
            if (!act || act->isSeparator() || !act->isVisible()) continue;
            if (QMenu* sub = act->menu()) {
                if (self(self, sub)) return true;
            } else {
                return true;
            }
        }
        return false;
    };
    const QList<QAction*> oldActions = classicMenuBar_->actions();
    for (QAction* action : oldActions) {
        classicMenuBar_->removeAction(action);
    }
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    QMenuBar* embeddedMenus = nullptr;
    if (current && current != workbenchPage_) {
        embeddedMenus = current->findChild<QMenuBar*>(QStringLiteral("sessionMenuBar"));
        for (QMenuBar* bar : current->findChildren<QMenuBar*>(QStringLiteral("sessionMenuBar"))) {
            bar->hide();
        }
    }
    if (embeddedMenus) {
        for (QAction* action : embeddedMenus->actions()) {
            if (!action || !action->isVisible()) continue;
            if (QMenu* sub = action->menu()) {
                if (!hasVisibleAction(hasVisibleAction, sub)) continue;
            }
            classicMenuBar_->addAction(action);
        }
    } else {
        for (QMenu* menu : defaultMenus_) {
            if (!hasVisibleAction(hasVisibleAction, menu)) continue;
            classicMenuBar_->addMenu(menu);
        }
    }
    classicMenuBar_->hide();
    classicMenuBar_->setMaximumHeight(0);
    if (titleBar_) {
        titleBar_->setHomeActive(!current || current == workbenchPage_);
    }
    syncChildActions();
}

void CompareWindow::openQuickSwitch()
{
    QMenu* menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("quickSwitchMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);

    if (!sessions_.isEmpty()) {
        for (int i = 0; i < sessions_.size(); ++i) {
            const OpenSession& session = sessions_.at(i);
            const QString prefix = (i == activeSessionIndex()) ? text("● ") : text("○ ");
            QAction* tabAction = menu->addAction(prefix + session.title);
            connect(tabAction, &QAction::triggered, this, [this, i]() {
                activateSession(i);
            });
        }
        menu->addSeparator();
    }
    QAction* homeAction = menu->addAction(apptheme::icon(apptheme::IconId::Home), text("返回现代主页"));
    connect(homeAction, &QAction::triggered, this, &CompareWindow::showWorkbench);
    if (newSessionMenu_) {
        menu->addMenu(newSessionMenu_);
    }
    menu->addSeparator();
    QAction* toggleThemeAction = menu->addAction(
        apptheme::icon(isDarkTheme() ? apptheme::IconId::Sun : apptheme::IconId::Moon),
        isDarkTheme() ? text("切换到现代浅色") : text("切换到石墨深色"));
    connect(toggleThemeAction, &QAction::triggered, this, [this]() {
        setThemeMode(isDarkTheme() ? QStringLiteral("light") : QStringLiteral("dark"));
    });
    if (appMenus_.settings) {
        menu->addAction(appMenus_.settings);
    }

    QPoint popupPos;
    if (titleBar_ && titleBar_->searchButton() && titleBar_->searchButton()->isVisible()) {
        QToolButton* btn = titleBar_->searchButton();
        popupPos = btn->mapToGlobal(QPoint(0, btn->height() + 4));
    } else if (titleBar_) {
        popupPos = mapToGlobal(QPoint(qMax(12, width() / 2 - 120), titleBar_->height() + 4));
    } else {
        popupPos = mapToGlobal(QPoint(24, 42));
    }
    menu->popup(popupPos);
}

QLabel* CompareWindow::activeStatusLabel() const
{
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    if (!current || current == workbenchPage_) {
        return nullptr;
    }
    for (QLabel* label : current->findChildren<QLabel*>()) {
        if (label->property("statusRole").toBool()) {
            return label;
        }
    }
    return nullptr;
}

void CompareWindow::showStatus(const QString& message, int timeoutMs)
{
    if (statusRestoreTimer_) {
        statusRestoreTimer_->stop();
    }
    if (QLabel* label = activeStatusLabel()) {
        statusBar()->clearMessage();
        statusBar()->setMaximumHeight(0);
        statusBar()->hide();
        if (savedStatusLabel_ != label) {
            savedStatusLabel_ = label;
            savedStatusText_ = label->text();
        }
        transientStatusText_ = message;
        label->setText(message);
        if (timeoutMs > 0 && statusRestoreTimer_) {
            statusRestoreTimer_->start(timeoutMs);
        }
        return;
    }
    savedStatusLabel_.clear();
    transientStatusText_.clear();
    statusBar()->showMessage(message, timeoutMs);
}

void CompareWindow::clearStatus()
{
    if (statusRestoreTimer_) {
        statusRestoreTimer_->stop();
    }
    if (savedStatusLabel_) {
        if (!transientStatusText_.isEmpty()
            && savedStatusLabel_->text() == transientStatusText_) {
            savedStatusLabel_->setText(savedStatusText_);
        }
        savedStatusLabel_.clear();
    }
    transientStatusText_.clear();
    statusBar()->clearMessage();
    statusBar()->setMaximumHeight(0);
    statusBar()->hide();
}

void CompareWindow::setViewActions(const QString& workflowId, QWidget* page)
{
    if (!viewRecompareAction_) {
        return;
    }

    const bool ordinaryTwoFileView = workflowId == QLatin1String("folder")
        || workflowId == QLatin1String("foldersync")
        || workflowId == QLatin1String("text")
        || workflowId == QLatin1String("image")
        || workflowId == QLatin1String("archive")
        || workflowId == QLatin1String("table")
        || workflowId == QLatin1String("executable")
        || workflowId == QLatin1String("media")
        || workflowId == QLatin1String("registry");
    viewRecompareAction_->setVisible(ordinaryTwoFileView);
    if (!ordinaryTwoFileView || !page) {
        viewRecompareAction_->setEnabled(false);
        return;
    }

    if (workflowId == QLatin1String("text")) {
        if (workflowux::TextPageContract* textPage = textPageContract(page)) {
            viewRecompareAction_->setEnabled(textPage->canRecompare());
        } else {
            viewRecompareAction_->setEnabled(false);
        }
        return;
    }
    if (auto* folderPage = qobject_cast<FolderCompareDialog*>(page)) {
        viewRecompareAction_->setEnabled(folderPage->canRecompare());
        return;
    }
    if (auto* tablePage = qobject_cast<TableCompareDialog*>(page)) {
        viewRecompareAction_->setEnabled(tablePage->canRecompare());
        return;
    }
    if (auto* imagePage = qobject_cast<ImageCompareDialog*>(page)) {
        viewRecompareAction_->setEnabled(imagePage->canRecompare());
        return;
    }
    if (auto* archivePage = qobject_cast<ArchiveCompareDialog*>(page)) {
        viewRecompareAction_->setEnabled(archivePage->canRecompare());
        return;
    }
    if (auto* executablePage = qobject_cast<ExecutableCompareDialog*>(page)) {
        viewRecompareAction_->setEnabled(executablePage->canRecompare());
        return;
    }
    if (auto* mediaPage = qobject_cast<MediaCompareDialog*>(page)) {
        viewRecompareAction_->setEnabled(mediaPage->canRecompare());
        return;
    }
    if (auto* registryPage = qobject_cast<RegistryCompareDialog*>(page)) {
        viewRecompareAction_->setEnabled(registryPage->canRecompare());
        return;
    }
    viewRecompareAction_->setEnabled(false);
}

void CompareWindow::dispatchViewAction(const QString& commandId)
{
    if (commandId != QLatin1String("recompare")) {
        return;
    }
    const int index = activeSessionIndex();
    if (index < 0 || index >= sessions_.size()) {
        return;
    }
    const OpenSession& session = sessions_.at(index);
    if (session.workflowId == QLatin1String("binary")
        || session.workflowId == QLatin1String("merge")
        || session.workflowId == QLatin1String("foldermerge")) {
        return;
    }
    QWidget* page = session.page;
    if (session.workflowId == QLatin1String("text")) {
        if (workflowux::TextPageContract* textPage = textPageContract(page)) {
            QTimer::singleShot(0, page, [textPage]() { textPage->recompare(); });
        }
        return;
    }
    if (auto* folderPage = qobject_cast<FolderCompareDialog*>(page)) {
        QMetaObject::invokeMethod(folderPage, &FolderCompareDialog::recompare, Qt::QueuedConnection);
        return;
    }
    if (auto* tablePage = qobject_cast<TableCompareDialog*>(page)) {
        QMetaObject::invokeMethod(tablePage, &TableCompareDialog::recompare, Qt::QueuedConnection);
        return;
    }
    if (auto* imagePage = qobject_cast<ImageCompareDialog*>(page)) {
        QMetaObject::invokeMethod(imagePage, &ImageCompareDialog::recompare, Qt::QueuedConnection);
        return;
    }
    if (auto* archivePage = qobject_cast<ArchiveCompareDialog*>(page)) {
        QMetaObject::invokeMethod(archivePage, &ArchiveCompareDialog::recompare, Qt::QueuedConnection);
        return;
    }
    if (auto* executablePage = qobject_cast<ExecutableCompareDialog*>(page)) {
        QMetaObject::invokeMethod(executablePage, &ExecutableCompareDialog::recompare, Qt::QueuedConnection);
        return;
    }
    if (auto* mediaPage = qobject_cast<MediaCompareDialog*>(page)) {
        QMetaObject::invokeMethod(mediaPage, &MediaCompareDialog::recompare, Qt::QueuedConnection);
        return;
    }
    if (auto* registryPage = qobject_cast<RegistryCompareDialog*>(page)) {
        QMetaObject::invokeMethod(registryPage, &RegistryCompareDialog::recompare, Qt::QueuedConnection);
        return;
    }
    const QString commandText = text("重新比较");
    showStatus(text("当前比较页暂不支持从公共菜单")
                   + commandText + text("。"), 5000);
}

void CompareWindow::activateWorkflowPage(const QString& workflowId,
                                         const QString& title,
                                         QWidget* page)
{
    if (!workflowStack_ || !page) {
        return;
    }
    page->setObjectName(workflowId + QStringLiteral("WorkflowPage"));
    page->setAttribute(Qt::WA_DeleteOnClose, false);
    if (page->isWindow()) {
        page->setWindowFlags(Qt::Widget);
    }
    page->setMinimumSize(0, 0);
    const QList<QTabBar*> embeddedTabs = page->findChildren<QTabBar*>(
        QStringLiteral("sessionTabs"));
    for (QTabBar* embeddedTab : embeddedTabs) {
        embeddedTab->setObjectName(QStringLiteral("embeddedSessionTitle"));
        embeddedTab->hide();
    }
    if (QWidget* nestedTitleBar = page->findChild<QWidget*>(
            QStringLiteral("textCustomTitleBar"))) {
        nestedTitleBar->hide();
    }
    for (QMenuBar* nestedMenuBar : page->findChildren<QMenuBar*>(
             QStringLiteral("sessionMenuBar"))) {
        nestedMenuBar->hide();
    }
    if (workflowStack_->indexOf(page) < 0) {
        workflowStack_->addWidget(page);
    }
    workflowStack_->setCurrentWidget(page);
    page->show();
    clearStatus();
    statusBar()->setMaximumHeight(0);
    statusBar()->hide();
    syncMenus();
    setViewActions(workflowId, page);
    setWindowTitle(title);
    activateWindow();
    page->setFocus(Qt::OtherFocusReason);
}

bool CompareWindow::startWorkflowCompare(QWidget* page)
{
    if (!page) return false;
    if (workflowux::TextPageContract* textPage = textPageContract(page)) {
        textPage->recompare();
        return true;
    }
    if (auto* p = qobject_cast<BinaryComparePage*>(page)) { p->recompare(); return true; }
    if (auto* p = qobject_cast<FolderCompareDialog*>(page)) { p->recompare(); return true; }
    if (auto* p = qobject_cast<ArchiveCompareDialog*>(page)) { p->recompare(); return true; }
    if (auto* p = qobject_cast<ExecutableCompareDialog*>(page)) { p->recompare(); return true; }
    if (auto* p = qobject_cast<TableCompareDialog*>(page)) { p->recompare(); return true; }
    if (auto* p = qobject_cast<ImageCompareDialog*>(page)) { p->recompare(); return true; }
    if (auto* p = qobject_cast<RegistryCompareDialog*>(page)) { p->recompare(); return true; }
    if (auto* p = qobject_cast<MediaCompareDialog*>(page)) { p->recompare(); return true; }
    return false;
}

void CompareWindow::showBinaryWorkspace()
{
    const int currentIndex = activeSessionIndex();
    if (currentIndex < 0
        || sessions_.at(currentIndex).workflowId != QLatin1String("binary")) {
        openSession(QStringLiteral("binary"));
        return;
    }
    activateSession(currentIndex);
    if (auto* bin = activeBinaryPage()) {
        bin->focusLeftPath();
    }
}

bool CompareWindow::openStartupArguments(const QStringList& arguments)
{
    if (arguments.isEmpty()) {
        return openStartup();
    }
    if (hasRunningTask()) {
        const QString busyMessage = text("当前任务正在运行，无法处理新的启动参数。");
        showStatus(busyMessage);
        return false;
    }

    if (arguments.size() == 1) {
        const QString path = QDir::toNativeSeparators(arguments.constFirst());
        if (path.endsWith(QStringLiteral(".bfcworkspace"), Qt::CaseInsensitive)) {
            QString error;
            if (!loadWorkspaceFile(path, &error)) {
                showStatus(text("无法从启动参数载入工作区：") + error);
                return false;
            }
            showStatus(text("已从启动参数恢复完整工作区：") + path, 10000);
            return true;
        }
        if (!path.endsWith(QStringLiteral(".bfcsession"), Qt::CaseInsensitive)) {
            const QString invalidArg = text("启动参数需要一个 .bfcworkspace 工作区、一个 .bfcsession 会话，或两个本地文件/文件夹。");
            showStatus(invalidArg);
            return false;
        }

        QString error;
        if (!loadSessionFile(path, &error)) {
            const QString loadError = text("无法从启动参数载入会话：") + error;
            showStatus(loadError);
            return false;
        }
        showStatus(text("已从启动参数载入会话：") + path, 10000);
        return true;
    }

    if (arguments.size() != 2) {
        const QString invalidCount = text("启动参数只支持一个 .bfcworkspace、一个 .bfcsession，或两个本地文件/文件夹。");
        showStatus(invalidCount);
        return false;
    }

    return openLocalPaths(arguments, text("启动参数"));
}

bool CompareWindow::openStartup()
{
    const QString page = apptheme::startupPage();
    if (page == QLatin1String("binary")) {
        openSession(QStringLiteral("binary"));
        if (auto* bin = activeBinaryPage()) {
            bin->setStatusMessage(
                text("已打开新的二进制比较页，请选择左右文件后按 F5 开始比较；需要会话主页可点击左上角“主页”。"));
        }
        return activeSessionIndex() >= 0
            && sessions_.at(activeSessionIndex()).workflowId == QLatin1String("binary");
    }
    if (page == QLatin1String("text") || page == QLatin1String("folder")) {
        openSession(page);
        return activeSessionIndex() >= 0
            && sessions_.at(activeSessionIndex()).workflowId == page;
    }
    showWorkbench();
    return workflowStack_ && workflowStack_->currentWidget() == workbenchPage_;
}

bool CompareWindow::openExplorerComparison(const QStringList& paths)
{
    return openLocalPaths(paths, text("资源管理器"));
}

bool CompareWindow::openLocalPaths(const QStringList& paths, const QString& sourceName)
{
    if (paths.size() != 2) {
        const QString msg = sourceName + text("需要两个本地文件或两个本地文件夹。");
        showStatus(msg);
        return false;
    }

    const QString leftPath = QDir::toNativeSeparators(paths.at(0));
    const QString rightPath = QDir::toNativeSeparators(paths.at(1));
    const QFileInfo leftInfo(leftPath);
    const QFileInfo rightInfo(rightPath);
    if (!leftInfo.exists() || !rightInfo.exists()) {
        const QString msg = sourceName + text("路径不存在，请重新选择两个本地项目。");
        showStatus(msg);
        return false;
    }

    if (leftInfo.isDir() && rightInfo.isDir()) {
        showFolderCompare();
        auto* folder = qobject_cast<FolderCompareDialog*>(workflowStack_->currentWidget());
        if (!folder || folder->rejectBusyDrop()) return false;
        folder->dropFolders({leftPath, rightPath}, std::nullopt);
        return true;
    }

    if (leftInfo.isFile() && rightInfo.isFile()) {
        return openRoutedFiles(leftPath, rightPath, sourceName);
    }

    const QString mismatch = sourceName + text("项目类型不一致：请使用两个文件，或两个文件夹。");
    showStatus(mismatch);
    return false;
}

int CompareWindow::childIndex(const QString& parentId, const QString& relPath) const
{
    if (parentId.isEmpty() || relPath.isEmpty()) {
        return -1;
    }
    const QString normRel = QDir::fromNativeSeparators(relPath.trimmed());
    for (int i = 0; i < sessions_.size(); ++i) {
        const OpenSession& s = sessions_.at(i);
        if (s.parentId == parentId
            && QString::compare(QDir::fromNativeSeparators(s.relPath),
                                normRel, Qt::CaseInsensitive) == 0) {
            return i;
        }
    }
    return -1;
}

QString CompareWindow::childTitle(const QString& leftPath,
                                  const QString& rightPath,
                                  const QString& relPath) const
{
    const QString leftName = leftPath.trimmed().isEmpty()
        ? QString()
        : QFileInfo(leftPath.trimmed()).fileName();
    const QString rightName = rightPath.trimmed().isEmpty()
        ? QString()
        : QFileInfo(rightPath.trimmed()).fileName();
    if (!leftName.isEmpty() && !rightName.isEmpty()
        && QString::compare(leftName, rightName, Qt::CaseInsensitive) != 0) {
        return leftName + QString::fromUtf8(" ↔ ") + rightName;
    }
    if (!leftName.isEmpty()) {
        return leftName;
    }
    if (!rightName.isEmpty()) {
        return rightName;
    }
    const QString relName = QFileInfo(QDir::fromNativeSeparators(relPath.trimmed())).fileName();
    return relName.isEmpty() ? text("文件比较") : relName;
}

QString CompareWindow::routeForFiles(const QString& leftPath,
                                     const QString& rightPath) const
{
    const bool singleSide = leftPath.isEmpty() != rightPath.isEmpty();
    const QString routeLeft = leftPath.isEmpty() ? rightPath : leftPath;
    const QString routeRight = rightPath.isEmpty() ? leftPath : rightPath;
    const QString wf = formatregistry::routeWorkflow(routeLeft, routeRight);
    if (singleSide) {
        if (wf == QLatin1String("text") || wf == QLatin1String("image")) {
            return wf;
        }
        if (wf == QLatin1String("registry")) {
            return QStringLiteral("text");
        }
        if (wf == QLatin1String("table")) {
            const QString ext = QFileInfo(routeLeft).suffix().toLower();
            if (ext != QLatin1String("xlsx")) {
                return QStringLiteral("text");
            }
        }
        return QStringLiteral("binary");
    }
    return wf;
}

void CompareWindow::syncChildActions()
{
    bool hasParent = false;
    bool canCopyRight = false;
    bool canCopyLeft = false;
    const int idx = activeSessionIndex();
    if (idx >= 0 && workflowStack_ && workflowStack_->currentWidget() != workbenchPage_) {
        const OpenSession& s = sessions_.at(idx);
        if (!s.parentId.isEmpty()) {
            const int pIdx = sessionIndex(s.parentId);
            auto* folder = pIdx >= 0
                ? qobject_cast<FolderCompareDialog*>(sessions_.at(pIdx).page)
                : nullptr;
            if (folder) {
                hasParent = true;
                const FolderCompareDialog::FileItem item = folder->findByRel(s.relPath);
                canCopyRight = !item.leftPath.isEmpty();
                canCopyLeft = !item.rightPath.isEmpty();
            }
        }
    }
    if (nextFileAction_) nextFileAction_->setEnabled(hasParent);
    if (prevFileAction_) prevFileAction_->setEnabled(hasParent);
    if (parentDirAction_) parentDirAction_->setEnabled(hasParent);
    if (copyRightNextAction_) copyRightNextAction_->setEnabled(canCopyRight);
    if (copyLeftNextAction_) copyLeftNextAction_->setEnabled(canCopyLeft);
}

bool CompareWindow::confirmLeaveEdits(const OpenSession& session,
                                      const QString& title,
                                      const QString& prompt,
                                      const QString& saveText,
                                      const QString& discardText)
{
    if (!pageHasUnsavedEdits(session)) {
        return true;
    }
    QMessageBox box(QMessageBox::Question, title, prompt,
                    QMessageBox::Save | QMessageBox::Yes | QMessageBox::No, this);
    box.setDefaultButton(QMessageBox::No);
    if (auto* btn = box.button(QMessageBox::Save)) btn->setText(saveText);
    if (auto* btn = box.button(QMessageBox::Yes)) btn->setText(discardText);
    if (auto* btn = box.button(QMessageBox::No)) btn->setText(text("取消"));
    const int chosen = box.exec();
    if (chosen == QMessageBox::No) {
        return false;
    }
    if (chosen == QMessageBox::Save) {
        bool saved = true;
        if (session.workflowId == QLatin1String("text") && session.page) {
            saved = static_cast<TextCompareDialog*>(session.page)->saveDirty();
        } else if (session.workflowId == QLatin1String("merge") && session.page) {
            saved = static_cast<TextMergeDialog*>(session.page)->saveResult();
        } else if (auto* bin = qobject_cast<BinaryComparePage*>(session.page)) {
            saved = bin->saveAllEdits();
        }
        return saved;
    }
    if (chosen == QMessageBox::Yes) {
        if (auto* bin = qobject_cast<BinaryComparePage*>(session.page)) {
            bin->discardEdits();
        }
    }
    return true;
}

bool CompareWindow::loadChildFile(int index,
                                  const QString& parentId,
                                  const QString& relPath,
                                  const QString& leftPath,
                                  const QString& rightPath)
{
    if (index < 0 || index >= sessions_.size()) {
        return false;
    }
    const QString targetWf = routeForFiles(leftPath, rightPath);
    const bool singleSide = leftPath.isEmpty() != rightPath.isEmpty();
    const bool isRight = leftPath.isEmpty();
    const QString& singlePath = isRight ? rightPath : leftPath;

    OpenSession& s = sessions_[index];
    if (s.workflowId != targetWf) {
        QWidget* newPage = createWorkflowPage(targetWf);
        if (!newPage) {
            return false;
        }
        QWidget* oldPage = s.page;
        if (oldPage) {
            if (classicMenuBar_) {
                for (QAction* act : classicMenuBar_->actions()) {
                    classicMenuBar_->removeAction(act);
                }
            }
            workflowStack_->removeWidget(oldPage);
            oldPage->deleteLater();
        }
        newPage->setObjectName(targetWf + QStringLiteral("WorkflowPage"));
        newPage->setAttribute(Qt::WA_DeleteOnClose, false);
        if (newPage->isWindow()) {
            newPage->setWindowFlags(Qt::Widget);
        }
        newPage->setMinimumSize(0, 0);
        for (QTabBar* tab : newPage->findChildren<QTabBar*>(QStringLiteral("sessionTabs"))) {
            tab->setObjectName(QStringLiteral("embeddedSessionTitle"));
            tab->hide();
        }
        if (QWidget* nestedTitle = newPage->findChild<QWidget*>(QStringLiteral("textCustomTitleBar"))) {
            nestedTitle->hide();
        }
        for (QMenuBar* bar : newPage->findChildren<QMenuBar*>(QStringLiteral("sessionMenuBar"))) {
            bar->hide();
        }
        workflowux::embedShell(newPage);
        if (workflowStack_->indexOf(newPage) < 0) {
            workflowStack_->addWidget(newPage);
        }
        s.workflowId = targetWf;
        s.page = newPage;
        if (targetWf == QLatin1String("text")) {
            if (workflowux::TextPageContract* tc = textPageContract(newPage)) {
                tc->setSession(s.sessionId);
            }
        }
        trackDirty(s.sessionId, targetWf, newPage);
        activateWorkflowPage(targetWf, s.title, newPage);
    }

    QWidget* page = sessions_.at(index).page;
    if (singleSide) {
        if (targetWf == QLatin1String("text")) {
            if (auto* td = qobject_cast<TextCompareDialog*>(page)) {
                td->previewSingleSide(isRight, singlePath);
            }
        } else if (targetWf == QLatin1String("image")) {
            if (auto* id = qobject_cast<ImageCompareDialog*>(page)) {
                id->previewSingleSide(isRight, singlePath);
            }
        } else if (auto* bin = qobject_cast<BinaryComparePage*>(page)) {
            bin->previewSingleSide(isRight, singlePath);
        }
    } else if (targetWf == QLatin1String("text")) {
        if (auto* td = qobject_cast<TextCompareDialog*>(page)) {
            td->openPair(leftPath, rightPath);
        }
    } else if (targetWf != QLatin1String("binary")) {
        auto setPath = [page](const QString& name, const QString& path) {
            if (QLineEdit* edit = page->findChild<QLineEdit*>(name)) {
                edit->setText(path);
                return true;
            }
            if (QComboBox* combo = page->findChild<QComboBox*>(name)) {
                combo->setCurrentText(path);
                return true;
            }
            return false;
        };
        setPath(targetWf + QStringLiteral("LeftPath"), leftPath);
        setPath(targetWf + QStringLiteral("RightPath"), rightPath);
        startWorkflowCompare(page);
    } else if (auto* bin = qobject_cast<BinaryComparePage*>(page)) {
        bin->openPair(leftPath, rightPath, true);
    }

    bindChild(index, parentId, relPath, leftPath, rightPath);
    return true;
}

void CompareWindow::stepChildFile(int dir)
{
    const int idx = activeSessionIndex();
    if (idx < 0 || !workflowStack_ || workflowStack_->currentWidget() == workbenchPage_) {
        return;
    }
    const QString parentId = sessions_.at(idx).parentId;
    const QString curRel = sessions_.at(idx).relPath;
    if (parentId.isEmpty()) {
        return;
    }
    const int parentIdx = sessionIndex(parentId);
    auto* folder = parentIdx >= 0
        ? qobject_cast<FolderCompareDialog*>(sessions_.at(parentIdx).page)
        : nullptr;
    if (!folder) {
        detachChildren(parentId);
        return;
    }
    if (folder->busy()) {
        showStatus(text("父文件夹正在运行任务，请等待完成后再切换差异文件。"), 6000);
        return;
    }
    if (taskRunning(sessions_.at(idx))) {
        showStatus(text("请先结束当前子会话中的比较任务再切换文件。"), 6000);
        return;
    }
    const FolderCompareDialog::FileItem next = folder->stepDiffFile(curRel, dir);
    if (!next.valid()) {
        showStatus(dir > 0 ? text("已到达父文件夹最后一个差异文件。")
                           : text("已到达父文件夹第一个差异文件。"), 5000);
        return;
    }
    if (!confirmLeaveEdits(sessions_.at(idx),
                           text("切换差异文件"),
                           text("当前文件包含未保存的文本或字节修改。是否先保存再切换？"),
                           text("保存并切换"),
                           text("放弃并切换"))) {
        return;
    }
    const int existing = childIndex(parentId, next.relPath);
    if (existing >= 0 && existing != idx) {
        activateSession(existing);
        folder->selectRel(next.relPath);
        int pos = 0;
        int total = 0;
        folder->diffPos(next.relPath, &pos, &total);
        showStatus(text("子会话 %1/%2：%3").arg(pos).arg(total).arg(sessions_.at(existing).title), 5000);
        return;
    }
    if (loadChildFile(idx, parentId, next.relPath, next.leftPath, next.rightPath)) {
        folder->selectRel(next.relPath);
        int pos = 0;
        int total = 0;
        folder->diffPos(next.relPath, &pos, &total);
        showStatus(text("子会话 %1/%2：%3").arg(pos).arg(total).arg(sessions_.at(idx).title), 5000);
    }
}

void CompareWindow::gotoParentFolder()
{
    const int idx = activeSessionIndex();
    if (idx < 0 || !workflowStack_ || workflowStack_->currentWidget() == workbenchPage_) {
        return;
    }
    const QString parentId = sessions_.at(idx).parentId;
    const QString curRel = sessions_.at(idx).relPath;
    if (parentId.isEmpty()) {
        return;
    }
    const int parentIdx = sessionIndex(parentId);
    if (parentIdx < 0) {
        detachChildren(parentId);
        return;
    }
    if (activateSession(parentIdx)) {
        if (auto* folder = qobject_cast<FolderCompareDialog*>(sessions_.at(parentIdx).page)) {
            folder->selectRel(curRel);
        }
    }
}

void CompareWindow::copyChildAndNext(bool toRight)
{
    const int idx = activeSessionIndex();
    if (idx < 0 || !workflowStack_ || workflowStack_->currentWidget() == workbenchPage_) {
        return;
    }
    const QString parentId = sessions_.at(idx).parentId;
    const QString curRel = sessions_.at(idx).relPath;
    if (parentId.isEmpty() || curRel.isEmpty()) {
        return;
    }
    const int parentIdx = sessionIndex(parentId);
    auto* folder = parentIdx >= 0
        ? qobject_cast<FolderCompareDialog*>(sessions_.at(parentIdx).page)
        : nullptr;
    if (!folder) {
        detachChildren(parentId);
        return;
    }
    if (folder->busy()) {
        showStatus(text("父文件夹正在运行任务，请等待完成后再复制文件。"), 6000);
        return;
    }
    if (taskRunning(sessions_.at(idx))) {
        showStatus(text("请先结束当前子会话中的比较任务再复制文件。"), 6000);
        return;
    }
    if (!confirmLeaveEdits(sessions_.at(idx),
                           text("复制文件并切换"),
                           text("当前文件包含未保存的文本或字节修改。是否先保存再复制？"),
                           text("保存并复制"),
                           text("放弃并复制"))) {
        return;
    }
    const FolderCompareDialog::FileItem next = folder->stepDiffFile(curRel, 1);
    QString error;
    if (!folder->copyRel(curRel, toRight, &error)) {
        showStatus(error, 8000);
        QMessageBox::warning(this, text("复制文件失败"), error);
        return;
    }
    if (next.valid()) {
        const int existing = childIndex(parentId, next.relPath);
        if (existing >= 0 && existing != idx) {
            activateSession(existing);
            folder->selectRel(next.relPath);
            showStatus((toRight ? text("已复制到右侧，已切换到下一差异文件：")
                                : text("已复制到左侧，已切换到下一差异文件："))
                           + sessions_.at(existing).title, 5000);
            return;
        }
        if (loadChildFile(idx, parentId, next.relPath, next.leftPath, next.rightPath)) {
            folder->selectRel(next.relPath);
            int pos = 0;
            int total = 0;
            folder->diffPos(next.relPath, &pos, &total);
            showStatus((toRight ? text("已复制到右侧；子会话 %1/%2：%3")
                                : text("已复制到左侧；子会话 %1/%2：%3"))
                           .arg(pos).arg(total).arg(sessions_.at(idx).title), 5000);
        }
        return;
    }
    const FolderCompareDialog::FileItem updated = folder->findByRel(curRel);
    if (updated.valid()) {
        loadChildFile(idx, parentId, updated.relPath, updated.leftPath, updated.rightPath);
        folder->selectRel(updated.relPath);
    }
    showStatus(toRight ? text("已复制到右侧；已到达父文件夹最后一个差异文件。")
                       : text("已复制到左侧；已到达父文件夹最后一个差异文件。"), 6000);
}

void CompareWindow::bindChild(int index,
                              const QString& parentId,
                              const QString& relPath,
                              const QString& leftPath,
                              const QString& rightPath)
{
    if (index < 0 || index >= sessions_.size() || parentId.isEmpty()) {
        return;
    }
    OpenSession& s = sessions_[index];
    s.parentId = parentId;
    s.relPath = QDir::fromNativeSeparators(relPath.trimmed());
    s.title = childTitle(leftPath, rightPath, s.relPath);
    s.state = workflowState(s.workflowId, s.page);
    s.baselineState = s.state;
    s.dirty = false;
    updateSessionTab(index);
    if (index == activeSessionIndex()) {
        setWindowTitle(s.title);
    }
    syncChildActions();
}

void CompareWindow::detachChildren(const QString& parentId,
                                   const FolderCompareDialog* keepExisting)
{
    if (parentId.isEmpty()) {
        return;
    }
    for (int i = 0; i < sessions_.size(); ++i) {
        OpenSession& s = sessions_[i];
        if (s.parentId != parentId) {
            continue;
        }
        if (keepExisting && !s.relPath.isEmpty() && keepExisting->findByRel(s.relPath).valid()) {
            updateSessionTab(i);
            continue;
        }
        s.parentId.clear();
        s.relPath.clear();
        updateSessionTab(i);
    }
    syncChildActions();
}

bool CompareWindow::openRoutedFiles(const QString& leftPath,
                                    const QString& rightPath,
                                    const QString& sourceName,
                                    const QString& parentId,
                                    const QString& relPath)
{
    const auto finishChild = [this, &parentId, &relPath, &leftPath, &rightPath]() {
        if (!parentId.isEmpty()) {
            bindChild(activeSessionIndex(), parentId, relPath, leftPath, rightPath);
        }
    };
    const bool singleSide = leftPath.isEmpty() != rightPath.isEmpty();
    const QString workflowId = routeForFiles(leftPath, rightPath);
    if (singleSide) {
        const bool isRight = leftPath.isEmpty();
        const QString& targetPath = isRight ? rightPath : leftPath;
        if (workflowId == QLatin1String("text")) {
            openSession(QStringLiteral("text"));
            if (auto* td = qobject_cast<TextCompareDialog*>(workflowStack_->currentWidget())) {
                td->previewSingleSide(isRight, targetPath);
                finishChild();
                showStatus(text("已从") + sourceName + text("打开单侧文本内容预览。"), 6000);
                return true;
            }
        }
        if (workflowId == QLatin1String("image")) {
            openSession(QStringLiteral("image"));
            if (auto* id = qobject_cast<ImageCompareDialog*>(workflowStack_->currentWidget())) {
                id->previewSingleSide(isRight, targetPath);
                finishChild();
                showStatus(text("已从") + sourceName + text("打开单侧图像预览。"), 6000);
                return true;
            }
        }
        if (auto* bin = ensureBinaryPage()) {
            bin->previewSingleSide(isRight, targetPath);
            finishChild();
            bin->setStatusMessage(text("已从") + sourceName + text("打开单侧二进制预览。"));
            return true;
        }
        return false;
    }
    if (workflowId != QLatin1String("binary")) {
        openSession(workflowId);
        QWidget* page = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        if (page) {
            auto setPath = [page](const QString& name, const QString& path) {
                if (QLineEdit* edit = page->findChild<QLineEdit*>(name)) {
                    edit->setText(path);
                    return true;
                }
                if (QComboBox* combo = page->findChild<QComboBox*>(name)) {
                    combo->setCurrentText(path);
                    return true;
                }
                return false;
            };
            const bool leftSet = setPath(workflowId + QStringLiteral("LeftPath"), leftPath);
            const bool rightSet = setPath(workflowId + QStringLiteral("RightPath"), rightPath);
            if (leftSet && rightSet) {
                startWorkflowCompare(page);
                finishChild();
                showStatus(text("已从") + sourceName
                               + text("按类型自动打开两个文件并开始比较。"), 6000);
                return true;
            }
        }
    }

    if (auto* bin = ensureBinaryPage()) {
        finishChild();
        bin->setStatusMessage(text("已从") + sourceName
                                  + text("载入两个文件，正在自动比较。"));
        bin->openPair(leftPath, rightPath, true);
        return true;
    }
    return false;
}

void CompareWindow::openDroppedUrls(const QVariantList& urls)
{
    handleDrop(urls, this);
}

void CompareWindow::openDroppedPath(const QString& path, bool rightSide)
{
    const QString normalized = QDir::toNativeSeparators(path);
    const QFileInfo info(normalized);
    if (!info.exists() || (!info.isFile() && !info.isDir())) {
        const QString msg = text("拖放路径不存在或不是普通文件/文件夹：") + normalized;
        showStatus(msg);
        return;
    }

    QWidget* page = workflowStack_ ? workflowStack_->currentWidget() : 0;
    const QString pageName = page ? page->objectName() : QString();
    QString workflowPrefix;
    if (pageName.endsWith(QStringLiteral("WorkflowPage"))) {
        workflowPrefix = pageName.left(pageName.size()
                                       - QStringLiteral("WorkflowPage").size());
    }
    if (auto* bin = qobject_cast<BinaryComparePage*>(page)) {
        bin->dropFiles({normalized}, rightSide);
        return;
    }
    if (page && !workflowPrefix.isEmpty()) {
        if (auto* folder = qobject_cast<FolderCompareDialog*>(page)) {
            folder->dropFolders({normalized}, rightSide);
            return;
        }
        if (auto* table = qobject_cast<TableCompareDialog*>(page)) {
            table->dropFiles({normalized}, rightSide);
            return;
        }
        if (auto* image = qobject_cast<ImageCompareDialog*>(page)) {
            image->dropFiles({normalized}, rightSide);
            return;
        }
        if (auto* archive = qobject_cast<ArchiveCompareDialog*>(page)) {
            archive->dropFiles({normalized}, rightSide);
            return;
        }
        if (auto* executable = qobject_cast<ExecutableCompareDialog*>(page)) {
            executable->dropFiles({normalized}, rightSide);
            return;
        }
        if (auto* media = qobject_cast<MediaCompareDialog*>(page)) {
            media->dropFiles({normalized}, rightSide);
            return;
        }
        if (auto* registry = qobject_cast<RegistryCompareDialog*>(page)) {
            registry->dropFiles({normalized}, rightSide);
            return;
        }
        if (!info.isDir()) {
            const QString leftName = workflowPrefix + QStringLiteral("LeftPath");
            const QString rightName = workflowPrefix + QStringLiteral("RightPath");
            auto setPath = [page](const QString& name, const QString& value) {
                if (QLineEdit* edit = page->findChild<QLineEdit*>(name)) {
                    edit->setText(value);
                    return true;
                }
                if (QComboBox* combo = page->findChild<QComboBox*>(name)) {
                    combo->setCurrentText(value);
                    return true;
                }
                return false;
            };
            const QString sideName = rightSide ? rightName : leftName;
            const bool pathSet = setPath(sideName, normalized);
            if (pathSet) {
                const bool leftReady = (page->findChild<QLineEdit*>(leftName)
                                        && !page->findChild<QLineEdit*>(leftName)->text().trimmed().isEmpty())
                    || (page->findChild<QComboBox*>(leftName)
                        && !page->findChild<QComboBox*>(leftName)->currentText().trimmed().isEmpty());
                const bool rightReady = (page->findChild<QLineEdit*>(rightName)
                                         && !page->findChild<QLineEdit*>(rightName)->text().trimmed().isEmpty())
                    || (page->findChild<QComboBox*>(rightName)
                        && !page->findChild<QComboBox*>(rightName)->currentText().trimmed().isEmpty());
                if (leftReady && rightReady) {
                    startWorkflowCompare(page);
                }
                return;
            }
        }
    }

    if (info.isDir()) {
        showFolderCompare();
        page = workflowStack_->currentWidget();
        auto* folderPage = qobject_cast<FolderCompareDialog*>(page);
        if (!folderPage) {
            showStatus(text("当前页面无法接收文件夹拖放。"));
            return;
        }
        folderPage->dropFolders({normalized}, rightSide);
        return;
    }

    if (auto* bin = ensureBinaryPage()) {
        bin->dropFiles({normalized}, rightSide);
    }
}

void CompareWindow::handleDrop(const QVariantList& urls, QWidget* target,
                               const QPointF& dropPosition)
{
    auto* textPage = textDropPage(target, this);
    if (!textPage && workflowStack_) {
        textPage = textPageContract(workflowStack_->currentWidget());
    }
    if (textPage && textPage->isComparisonRunning()) {
        textPage->setDropStatus(dropBusyText());
        return;
    }
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    auto* binary = qobject_cast<BinaryComparePage*>(current);
    if (binary && binary->rejectBusyDrop()) return;
    auto* folder = qobject_cast<FolderCompareDialog*>(current);
    if (folder && folder->rejectBusyDrop()) return;
    auto* table = qobject_cast<TableCompareDialog*>(current);
    auto* image = qobject_cast<ImageCompareDialog*>(current);
    auto* archive = qobject_cast<ArchiveCompareDialog*>(current);
    auto* executable = qobject_cast<ExecutableCompareDialog*>(current);
    auto* media = qobject_cast<MediaCompareDialog*>(current);
    auto* registry = qobject_cast<RegistryCompareDialog*>(current);
    auto* textMerge = qobject_cast<TextMergeDialog*>(current);
    auto* folderMerge = qobject_cast<FolderMergeDialog*>(current);
    if (table && table->rejectBusyDrop()) return;
    if (image && image->rejectBusyDrop()) return;
    if (archive && archive->rejectBusyDrop()) return;
    if (executable && executable->rejectBusyDrop()) return;
    if (media && media->rejectBusyDrop()) return;
    if (registry && registry->rejectBusyDrop()) return;
    if (textMerge && textMerge->rejectBusyDrop()) return;
    const auto showDropStatus = [this, textPage, binary, folder, table, image, archive, executable, media, registry, textMerge, folderMerge](const QString& message) {
        if (textPage) {
            textPage->setDropStatus(message);
        } else if (binary) {
            binary->setDropStatus(message);
        } else if (folder) {
            folder->setDropStatus(message);
        } else if (table) {
            table->setDropStatus(message);
        } else if (image) {
            image->setDropStatus(message);
        } else if (archive) {
            archive->setDropStatus(message);
        } else if (executable) {
            executable->setDropStatus(message);
        } else if (media) {
            media->setDropStatus(message);
        } else if (registry) {
            registry->setDropStatus(message);
        } else if (textMerge) {
            textMerge->setDropStatus(message);
        } else if (folderMerge) {
            folderMerge->setDropStatus(message);
        } else {
            showStatus(message);
        }
    };
    if (urls.isEmpty()) {
        showDropStatus(text("拖放内容中没有本地文件或文件夹。"));
        return;
    }
    const int maxDropCount = (textMerge || folderMerge) ? 3 : 2;
    if (urls.size() > maxDropCount) {
        showDropStatus(maxDropCount == 3
                           ? text("三方合并一次最多拖放三个本地文件或文件夹。")
                           : text("一次拖放最多只能比较两个本地文件或文件夹。"));
        return;
    }

    QStringList paths;
    for (const QVariant& value : urls) {
        QUrl url = value.toUrl();
        if (!url.isValid()) {
            url = QUrl(value.toString());
        }
        if (!url.isLocalFile()) {
            showDropStatus(text("拖放只支持本地文件或文件夹。"));
            return;
        }
        const QString path = QDir::toNativeSeparators(url.toLocalFile());
        const QFileInfo info(path);
        if (!info.exists() || (!info.isFile() && !info.isDir())) {
            showDropStatus(textPage ? text("拖放项目不存在或不是普通文件/文件夹。")
                                    : text("拖放路径不存在或不是普通文件/文件夹：") + path);
            return;
        }
        paths.append(path);
    }

    if (textPage) {
        textPage->dropFiles(paths, target, dropPosition);
        return;
    }
    const auto dropGlobal = target && dropPosition.x() >= 0 && dropPosition.y() >= 0
        ? std::optional<QPoint>(target->mapToGlobal(dropPosition.toPoint()))
        : std::nullopt;
    if (binary) {
        std::optional<bool> side = dropGlobal ? binary->dropSide(*dropGlobal) : std::nullopt;
        if (!side && target) {
            QWidget* cur = target;
            while (cur && cur != binary) {
                const QVariant prop = cur->property("binaryInputSide");
                if (prop.isValid()) {
                    const auto bs = static_cast<bincompare::BinaryInputSide>(prop.toInt());
                    if (bs == bincompare::BinaryInputSide::Right) { side = true; break; }
                    if (bs == bincompare::BinaryInputSide::Left) { side = false; break; }
                }
                const QString name = cur->objectName();
                if (name.contains(QStringLiteral("right"), Qt::CaseInsensitive)) { side = true; break; }
                if (name.contains(QStringLiteral("left"), Qt::CaseInsensitive)) { side = false; break; }
                cur = cur->parentWidget();
            }
        }
        binary->dropFiles(paths, side);
        return;
    }
    if (folder) {
        const auto side = dropGlobal ? folder->dropSide(*dropGlobal) : std::nullopt;
        folder->dropFolders(paths, side);
        return;
    }
    if (table) {
        const auto side = dropGlobal ? table->dropSide(*dropGlobal) : std::nullopt;
        table->dropFiles(paths, side);
        return;
    }
    if (image) {
        const auto side = dropGlobal ? image->dropSide(*dropGlobal) : std::nullopt;
        image->dropFiles(paths, side);
        return;
    }
    if (archive) {
        const auto side = dropGlobal ? archive->dropSide(*dropGlobal) : std::nullopt;
        archive->dropFiles(paths, side);
        return;
    }
    if (executable) {
        const auto side = dropGlobal ? executable->dropSide(*dropGlobal) : std::nullopt;
        executable->dropFiles(paths, side);
        return;
    }
    if (media) {
        const auto side = dropGlobal ? media->dropSide(*dropGlobal) : std::nullopt;
        media->dropFiles(paths, side);
        return;
    }
    if (registry) {
        const auto side = dropGlobal ? registry->dropSide(*dropGlobal) : std::nullopt;
        registry->dropFiles(paths, side);
        return;
    }
    if (textMerge) {
        const auto slot = dropGlobal ? textMerge->dropSlot(*dropGlobal) : std::nullopt;
        textMerge->dropFiles(paths, slot);
        return;
    }
    if (folderMerge) {
        const auto slot = dropGlobal ? folderMerge->dropSlot(*dropGlobal) : std::nullopt;
        folderMerge->dropFolders(paths, slot);
        return;
    }

    bool rightSide = false;
    bool hasSide = false;
    if (target) {
        QWidget* cur = target;
        while (cur && cur != this) {
            const QString name = cur->objectName();
            if (name.contains(QStringLiteral("right"), Qt::CaseInsensitive)) {
                rightSide = true;
                hasSide = true;
                break;
            }
            if (name.contains(QStringLiteral("left"), Qt::CaseInsensitive)) {
                rightSide = false;
                hasSide = true;
                break;
            }
            cur = cur->parentWidget();
        }
    }
    if (!hasSide && target && dropPosition.x() >= 0 && dropPosition.y() >= 0) {
        const QPoint globalPoint = target->mapToGlobal(dropPosition.toPoint());
        QWidget* page = target;
        while (page && page != this
               && !page->objectName().endsWith(QStringLiteral("WorkflowPage"))) {
            page = page->parentWidget();
        }
        if (!page || page == this) {
            page = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        }
        if (page) {
            if (const auto resolved = workflowux::resolveDropSide(page, globalPoint, {}, {})) {
                rightSide = *resolved;
                hasSide = true;
            }
        }
    }

    if (paths.size() == 1) {
        openDroppedPath(paths.constFirst(), hasSide && rightSide);
        return;
    }
    const QFileInfo first(paths.at(0));
    const QFileInfo second(paths.at(1));
    if (first.isDir() != second.isDir()) {
        showDropStatus(text("拖放的两个项目必须同为文件或同为文件夹。"));
        return;
    }

    QWidget* page = workflowStack_ ? workflowStack_->currentWidget() : 0;
    const QString pageName = page ? page->objectName() : QString();
    QString workflowPrefix;
    if (pageName.endsWith(QStringLiteral("WorkflowPage"))) {
        workflowPrefix = pageName.left(pageName.size()
                                       - QStringLiteral("WorkflowPage").size());
    }
    if (!workflowPrefix.isEmpty() && workflowPrefix != QLatin1String("binary")) {
        auto setPath = [page](const QString& name, const QString& path) {
            if (QLineEdit* edit = page->findChild<QLineEdit*>(name)) {
                edit->setText(path);
                return true;
            }
            if (QComboBox* combo = page->findChild<QComboBox*>(name)) {
                combo->setCurrentText(path);
                return true;
            }
            return false;
        };
        const bool leftSet = setPath(workflowPrefix + QStringLiteral("LeftPath"), paths.at(0));
        const bool rightSet = setPath(workflowPrefix + QStringLiteral("RightPath"), paths.at(1));
        if (leftSet && rightSet) {
            if (!startWorkflowCompare(page)) {
                showStatus(text("当前比较页面无法自动开始比较。"));
            }
            return;
        }
    }
    openLocalPaths(paths, text("比较页拖放"));
}

void CompareWindow::showSettings()
{
    SettingsDialog* dialog = new SettingsDialog(this);
    connect(dialog, &QDialog::accepted, this, [this]() {
        showStatus(text("设置已保存并应用到所有窗口。"), 8000);
    });
    dialog->show();
    apptheme::applyWindowFrame(dialog, apptheme::isDark());
}

void CompareWindow::updateFormatActions()
{
    struct ActionBinding {
        QAction* action;
        const char* id;
    };
    const ActionBinding bindings[] = {
        {binaryCompareAction_, "binary"},
        {textCompareAction_, "text"},
        {textMergeAction_, "text"},
        {tableCompareAction_, "table"},
        {imageCompareAction_, "picture"},
        {archiveCompareAction_, "archive"},
        {executableCompareAction_, "executable"},
        {mediaCompareAction_, "media"},
        {registryCompareAction_, "registry"}
    };
    for (const ActionBinding& binding : bindings) {
        QAction* action = binding.action;
        QString baseToolTip = action->property("formatBaseToolTip").toString();
        if (baseToolTip.isEmpty()) {
            baseToolTip = action->toolTip();
            action->setProperty("formatBaseToolTip", baseToolTip);
        }
        const bool enabled = formatregistry::isEnabled(QString::fromLatin1(binding.id));
        action->setEnabled(enabled);
        const QString toolTip = enabled
            ? baseToolTip
            : baseToolTip + text(" 当前已在设置中禁用，可在工具 → 设置 → 格式与归档中重新启用。");
        action->setToolTip(toolTip);
        action->setStatusTip(toolTip);
        action->setWhatsThis(toolTip);
    }
}

bool CompareWindow::saveCurrentSessionFile(const QString& path,
                                           bool saveAsCopy,
                                           QString* error)
{
    const int index = activeSessionIndex();
    if (index < 0) {
        if (error) *error = text("当前没有可保存的会话。");
        return false;
    }
    if (hasRunningTask()) {
        if (error) *error = text("当前任务正在运行，不能保存稳定会话。");
        return false;
    }
    if (path.trimmed().isEmpty()) {
        if (error) *error = text("会话保存路径不能为空。");
        return false;
    }

    captureSessionState(index);
    OpenSession& openSession = sessions_[index];
    if (openSession.locked && !saveAsCopy) {
        if (error) *error = text("会话已锁定，不能覆盖保存；请先解锁或使用会话另存为。");
        return false;
    }

    bincompare::WorkspaceEntry entry;
    entry.sessionId = openSession.sessionId;
    entry.workflowId = openSession.workflowId;
    entry.title = openSession.title;
    entry.state = openSession.state;
    entry.locked = saveAsCopy ? false : openSession.locked;
    if (!validateWorkspaceEntry(entry, error)) {
        return false;
    }

    bincompare::WorkflowSession session;
    session.sessionId = entry.sessionId;
    session.workflowId = entry.workflowId;
    session.title = entry.title;
    session.state = entry.state;
    session.locked = entry.locked;
    if (!bincompare::saveWorkflowSession(path, session, error)) {
        return false;
    }

    openSession.savedPath = QDir::toNativeSeparators(path);
    openSession.locked = session.locked;
    openSession.baselineState = openSession.state;
    openSession.dirty = false;
    rememberSession(path);
    updateSessionTab(index);
    showStatus(text("会话已保存：") + path, 10000);
    return true;
}

void CompareWindow::saveSession()
{
    const int index = activeSessionIndex();
    if (index < 0) {
        QMessageBox::warning(this, text("无法保存会话"),
                             text("当前没有可保存的会话。"));
        return;
    }
    if (sessions_.at(index).savedPath.isEmpty()) {
        saveSessionAs();
        return;
    }
    QString error;
    if (!saveCurrentSessionFile(sessions_.at(index).savedPath, false, &error)) {
        QMessageBox::warning(this, text("保存会话失败"), error);
    }
}

void CompareWindow::saveSessionAs()
{
    const int index = activeSessionIndex();
    if (index < 0) {
        QMessageBox::warning(this, text("无法另存会话"),
                             text("当前没有可保存的会话。"));
        return;
    }
    const QString suggested = sessions_.at(index).title + text(".bfcsession");
    QString path = QFileDialog::getSaveFileName(
        this, text("会话另存为"), suggested, text("Compare 会话 (*.bfcsession)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += text(".bfcsession");
    }
    QString error;
    if (!saveCurrentSessionFile(path, true, &error)) {
        QMessageBox::warning(this, text("会话另存失败"), error);
    }
}

bool CompareWindow::loadSessionFile(const QString& path, QString* error)
{
    if (hasRunningTask()) {
        if (error) *error = text("当前任务正在运行，不能载入会话。");
        return false;
    }
    if (sessions_.size() >= kMaximumOpenSessions) {
        if (error) *error = text("当前工作区最多只能打开 64 个会话。");
        return false;
    }

    bincompare::WorkflowSession saved;
    bool legacy = false;
    if (!readWorkflowSessionFile(path, &saved, &legacy, error)) {
        return false;
    }

    bincompare::WorkspaceEntry entry;
    entry.sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    entry.workflowId = saved.workflowId;
    entry.title = saved.title;
    entry.state = saved.state;
    entry.locked = saved.locked;
    if (!validateWorkspaceEntry(entry, error)) {
        return false;
    }

    QWidget* page = createWorkflowPage(entry.workflowId);
    if (!page) {
        if (error) *error = text("无法创建会话页面：") + entry.workflowId;
        return false;
    }
    if (!applyWorkflowState(entry.workflowId, page, entry.state, error)) {
        delete page;
        return false;
    }
    if (entry.workflowId == QLatin1String("text")) {
        static_cast<TextCompareDialog*>(page)->setSessionOrigin(
            texttask::TextSessionOrigin::SavedSession);
    }

    addSession(entry.sessionId,
               entry.workflowId,
               entry.title,
               page,
               entry.state,
               true,
               entry.locked,
               legacy ? QString() : QDir::toNativeSeparators(path));
    rememberSession(path);
    showStatus(
        legacy
            ? text("已载入旧版二进制会话；再次保存时将使用通用会话格式：") + path
            : text("已载入保存的会话：") + path,
        10000);
    return true;
}

void CompareWindow::loadSession()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("载入会话"), QString(),
        text("Compare 会话 (*.bfcsession);;所有文件 (*.*)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!loadSessionFile(path, &error)) {
        QMessageBox::warning(this, text("载入会话失败"), error);
    }
}

void CompareWindow::lockSession(bool locked)
{
    const int index = activeSessionIndex();
    if (index < 0 || sessions_.at(index).savedPath.isEmpty()) {
        lockSessionAction_->setChecked(false);
        QMessageBox::warning(this, text("无法锁定会话"),
                             text("请先保存当前会话。"));
        return;
    }

    const QStringList paths = rememberedSessionPaths();
    const int savedIndex = paths.indexOf(sessions_.at(index).savedPath);
    QString error;
    if (savedIndex < 0
        || !lockSaved(savedIndex, locked, &error)) {
        lockSessionAction_->setChecked(sessions_.at(index).locked);
        QMessageBox::warning(this, text("修改锁定状态失败"), error);
        return;
    }
    sessions_[index].locked = locked;
    updateSessionTab(index);
    showStatus(
        locked ? text("会话已锁定。") : text("会话已解锁。"), 10000);
}

QJsonObject CompareWindow::workflowState(const QString& workflowId, QWidget* page) const
{
    if (const auto* bin = qobject_cast<BinaryComparePage*>(page)) return bin->sessionState();
    if (const auto* folder = qobject_cast<FolderCompareDialog*>(page)) return folder->sessionState();
    if (const auto* table = qobject_cast<TableCompareDialog*>(page)) return table->sessionState();
    if (const auto* image = qobject_cast<ImageCompareDialog*>(page)) return image->sessionState();
    if (const auto* archive = qobject_cast<ArchiveCompareDialog*>(page)) return archive->sessionState();
    if (const auto* executable = qobject_cast<ExecutableCompareDialog*>(page)) return executable->sessionState();
    if (const auto* media = qobject_cast<MediaCompareDialog*>(page)) return media->sessionState();
    if (const auto* registry = qobject_cast<RegistryCompareDialog*>(page)) return registry->sessionState();
    if (const auto* textMerge = qobject_cast<TextMergeDialog*>(page)) return textMerge->sessionState();
    if (const auto* folderMerge = qobject_cast<FolderMergeDialog*>(page)) return folderMerge->sessionState();
    QJsonObject state;
    if (!page) {
        return state;
    }

    if (workflowId == QLatin1String("text")) {
        const workflowux::TextPageContract* textPage = textPageContract(page);
        if (!textPage) {
            return state;
        }
        const texttask::TextSessionState snapshot = textPage->sessionState();
        state.insert(QStringLiteral("textLeftPath"), snapshot.leftPath);
        state.insert(QStringLiteral("textRightPath"), snapshot.rightPath);
        state.insert(QStringLiteral("textIgnoreWhitespace"),
                     snapshot.options.ignoreWhitespace);
        state.insert(QStringLiteral("textIgnoreLeadWs"), snapshot.options.ignoreLeadWs);
        state.insert(QStringLiteral("textIgnoreInnerWs"), snapshot.options.ignoreInnerWs);
        state.insert(QStringLiteral("textIgnoreTrailWs"), snapshot.options.ignoreTrailWs);
        state.insert(QStringLiteral("textIgnoreCase"), snapshot.options.ignoreCase);
        state.insert(QStringLiteral("textCompareEol"), snapshot.options.compareEol);
        state.insert(QStringLiteral("textIgnoreComments"), snapshot.options.ignoreComments);
        state.insert(QStringLiteral("textOrphansImportant"), snapshot.options.orphansImportant);
        state.insert(QStringLiteral("textHideMinor"), snapshot.options.hideMinor);
        state.insert(QStringLiteral("textIgnoreRegex"),
                     snapshot.options.ignorePatterns.join(QStringLiteral("; ")));
        state.insert(QStringLiteral("textReplacementRules"),
                     snapshot.options.replacementRules.join(QStringLiteral("; ")));
        state.insert(QStringLiteral("textDetectMovedBlocks"),
                     snapshot.options.detectMovedBlocks);
        state.insert(QStringLiteral("textAlignMode"),
                     textcompare::alignModeKey(snapshot.options.alignMode));
        state.insert(QStringLiteral("textStructuredFormat"),
                     textcompare::structuredFormatKey(snapshot.options.structuredFormat));
        state.insert(QStringLiteral("textSkewTolerance"),
                     snapshot.options.skewTolerance);
        state.insert(QStringLiteral("textUseCloseness"),
                     snapshot.options.useCloseness);
        state.insert(QStringLiteral("textNeverAlignDiffs"),
                     snapshot.options.neverAlignDiffs);
        state.insert(QStringLiteral("textMaxDifferences"),
                     static_cast<int>(snapshot.options.maxDifferences));
        state.insert(QStringLiteral("textStopAtMaxDifferences"),
                     snapshot.options.stopAfterMaxDifferences);
        QJsonArray bookmarks;
        for (const QPair<int, quint64>& bookmark : snapshot.bookmarks) {
            QJsonObject value;
            value.insert(QStringLiteral("number"), bookmark.first);
            value.insert(QStringLiteral("line"), QString::number(bookmark.second));
            bookmarks.append(value);
        }
        state.insert(QStringLiteral("textBookmarks"), bookmarks);
        state.insert(QStringLiteral("textLeftInputOrigin"),
                     originName(snapshot.leftInputOrigin));
        state.insert(QStringLiteral("textRightInputOrigin"),
                     originName(snapshot.rightInputOrigin));
        return state;
    }
    return state;
}

bincompare::CompareWorkspace CompareWindow::currentWorkspace()
{
    captureSessionState(activeSessionIndex());
    bincompare::CompareWorkspace workspace;
    QRect windowGeometry = isMaximized() ? normalGeometry() : geometry();
    if (!windowGeometry.isValid()) {
        windowGeometry = geometry();
    }
    workspace.windowX = windowGeometry.x();
    workspace.windowY = windowGeometry.y();
    workspace.windowWidth = windowGeometry.width();
    workspace.windowHeight = windowGeometry.height();
    workspace.maximized = isMaximized();
    workspace.activeSessionId = activeSessionId_.isEmpty()
        ? QStringLiteral("workbench")
        : activeSessionId_;

    for (int index = 0; index < sessions_.size(); ++index) {
        OpenSession& session = sessions_[index];
        session.state = workflowState(session.workflowId, session.page);
        bincompare::WorkspaceEntry entry;
        entry.sessionId = session.sessionId;
        entry.workflowId = session.workflowId;
        entry.title = session.title;
        entry.state = session.state;
        entry.locked = session.locked;
        workspace.entries.append(entry);
    }
    return workspace;
}

bool CompareWindow::validateWorkspaceForWindow(
    const bincompare::CompareWorkspace& workspace,
    QString* error) const
{
    if (!bincompare::validateCompareWorkspace(workspace, error)) {
        return false;
    }

    for (const bincompare::WorkspaceEntry& entry : workspace.entries) {
        const QVector<WorkspaceControl> controls = workspaceControls(entry.workflowId);
        QSet<QString> expectedKeys;
        for (const WorkspaceControl& control : controls) {
            const QString key = QString::fromLatin1(control.objectName);
            const QJsonValue value = entry.state.value(key);
            const bool missingLegacyTextMax =
                entry.workflowId == QLatin1String("text")
                && key == QLatin1String("textMaxDifferences")
                && value.isUndefined();
            if (!missingLegacyTextMax) {
                expectedKeys.insert(key);
            }
            if (missingLegacyTextMax) {
                continue;
            }
            if ((control.type == WorkspaceLineEdit || control.type == WorkspaceComboText)
                && !value.isString()) {
                if (error) *error = text("工作区文本参数无效：") + key;
                return false;
            }
            if (control.type == WorkspaceCheckBox && !value.isBool()) {
                if (error) *error = text("工作区开关参数无效：") + key;
                return false;
            }
            if (control.type == WorkspaceSpinBox
                || control.type == WorkspaceComboIndex
                || control.type == WorkspaceDoubleSpinBox) {
                if (!value.isDouble() || !std::isfinite(value.toDouble())
                    || value.toDouble() < control.minimum
                    || value.toDouble() > control.maximum
                    || ((control.type == WorkspaceSpinBox
                         || control.type == WorkspaceComboIndex)
                        && std::floor(value.toDouble()) != value.toDouble())) {
                    if (error) *error = text("工作区数值参数超出有效范围：") + key;
                    return false;
                }
            }
        }

        if (entry.workflowId == QLatin1String("binary")) {
            expectedKeys.insert(QStringLiteral("binaryBookmarks"));
            quint64 value = 0;
            if (!readWorkspace64(entry.state, QStringLiteral("binaryStartOffsetA"), &value)
                || !readWorkspace64(entry.state, QStringLiteral("binaryStartOffsetB"), &value)
                || !readWorkspace64(entry.state, QStringLiteral("binaryCompareLength"), &value)) {
                if (error) *error = text("工作区二进制范围参数无效。");
                return false;
            }
            quint64 lineBytes = 0;
            quint64 blockSizeMb = 0;
            quint64 maxDifferences = 0;
            if (!readWorkspace64(entry.state, QStringLiteral("binaryLineBytes"), &lineBytes)
                || lineBytes < 1 || lineBytes > 256
                || !readWorkspace64(entry.state,
                                        QStringLiteral("binaryBlockSizeMb"),
                                        &blockSizeMb)
                || blockSizeMb < 1 || blockSizeMb > 1024
                || !readWorkspace64(entry.state,
                                        QStringLiteral("maxDifferences"),
                                        &maxDifferences)
                || maxDifferences == 0) {
                if (error) *error = text("工作区二进制显示参数超出有效范围。");
                return false;
            }
            const QJsonValue bookmarkValue = entry.state.value(
                QStringLiteral("binaryBookmarks"));
            if (!bookmarkValue.isArray()) {
                if (error) *error = text("工作区二进制书签列表无效。");
                return false;
            }
            for (const QJsonValue& bookmark : bookmarkValue.toArray()) {
                bool ok = false;
                const QString raw = bookmark.isString() ? bookmark.toString() : QString();
                raw.toULongLong(&ok, 10);
                if (!ok || raw.startsWith(QLatin1Char('-'))) {
                    if (error) *error = text("工作区二进制书签值无效。");
                    return false;
                }
            }
        } else if (entry.workflowId == QLatin1String("text")) {
            const auto validateInputOrigin = [&](const QString& key,
                                                 const QString& sideName) {
                const QJsonValue value = entry.state.value(key);
                if (value.isUndefined()) {
                    return true;
                }
                expectedKeys.insert(key);
                texttask::TextInputOrigin origin;
                if (!parseTextInputOrigin(value, &origin)) {
                    if (error) {
                        *error = text("工作区文本") + sideName
                            + text("输入来源无效。");
                    }
                    return false;
                }
                return true;
            };
            if (!validateInputOrigin(QStringLiteral("textLeftInputOrigin"),
                                     text("左侧"))
                || !validateInputOrigin(QStringLiteral("textRightInputOrigin"),
                                        text("右侧"))) {
                return false;
            }
            for (const char* optBoolKey : {"textIgnoreLeadWs", "textIgnoreInnerWs",
                                           "textIgnoreTrailWs", "textCompareEol",
                                           "textIgnoreComments", "textOrphansImportant",
                                           "textHideMinor"}) {
                const QString key = QString::fromLatin1(optBoolKey);
                const QJsonValue val = entry.state.value(key);
                if (!val.isUndefined()) {
                    if (!val.isBool()) {
                        if (error) *error = text("工作区文本规则开关参数无效：") + key;
                        return false;
                    }
                    expectedKeys.insert(key);
                }
            }
            const QJsonValue ignoreRegexValue = entry.state.value(
                QStringLiteral("textIgnoreRegex"));
            if (!ignoreRegexValue.isUndefined()) {
                if (!ignoreRegexValue.isString() || ignoreRegexValue.toString().size() > 4096) {
                    if (error) *error = text("工作区文本不重要正则参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textIgnoreRegex"));
            }
            const QJsonValue replacementRulesValue = entry.state.value(
                QStringLiteral("textReplacementRules"));
            if (!replacementRulesValue.isUndefined()) {
                if (!replacementRulesValue.isString() || replacementRulesValue.toString().size() > 4096) {
                    if (error) *error = text("工作区文本等价替换规则参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textReplacementRules"));
            }
            const QJsonValue detectMovedValue = entry.state.value(
                QStringLiteral("textDetectMovedBlocks"));
            if (!detectMovedValue.isUndefined()) {
                if (!detectMovedValue.isBool()) {
                    if (error) *error = text("工作区文本移动块检测参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textDetectMovedBlocks"));
            }
            const QJsonValue alignModeValue = entry.state.value(
                QStringLiteral("textAlignMode"));
            if (!alignModeValue.isUndefined()) {
                bool alignOk = false;
                if (!alignModeValue.isString()
                    || (textcompare::parseAlignMode(alignModeValue.toString(), &alignOk), !alignOk)) {
                    if (error) *error = text("工作区文本对齐算法无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textAlignMode"));
            }
            const QJsonValue structuredValue = entry.state.value(
                QStringLiteral("textStructuredFormat"));
            if (!structuredValue.isUndefined()) {
                bool structuredOk = false;
                if (!structuredValue.isString()
                    || (textcompare::parseStructuredFormat(structuredValue.toString(), &structuredOk),
                        !structuredOk)) {
                    if (error) *error = text("工作区文本结构化预处理模式无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textStructuredFormat"));
            }
            const QJsonValue skewValue = entry.state.value(
                QStringLiteral("textSkewTolerance"));
            if (!skewValue.isUndefined()) {
                const int skew = skewValue.toInt(-1);
                if (!skewValue.isDouble() || skewValue.toDouble() != skew
                    || skew < 1 || skew > 100000) {
                    if (error) *error = text("工作区文本歪斜容差超出有效范围。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textSkewTolerance"));
            }
            const QJsonValue closeValue = entry.state.value(
                QStringLiteral("textUseCloseness"));
            if (!closeValue.isUndefined()) {
                if (!closeValue.isBool()) {
                    if (error) *error = text("工作区文本接近匹配参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textUseCloseness"));
            }
            const QJsonValue neverAlignValue = entry.state.value(
                QStringLiteral("textNeverAlignDiffs"));
            if (!neverAlignValue.isUndefined()) {
                if (!neverAlignValue.isBool()) {
                    if (error) *error = text("工作区文本绝不对齐差异行参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("textNeverAlignDiffs"));
            }
            const QJsonValue bookmarkValue = entry.state.value(
                QStringLiteral("textBookmarks"));
            if (!bookmarkValue.isUndefined()) {
                expectedKeys.insert(QStringLiteral("textBookmarks"));
            }
            if (!bookmarkValue.isUndefined()
                && (!bookmarkValue.isArray() || bookmarkValue.toArray().size() > 10)) {
                if (error) *error = text("工作区文本书签列表无效。");
                return false;
            }
            QSet<int> numbers;
            QSet<quint64> lines;
            for (const QJsonValue& bookmark : bookmarkValue.toArray()) {
                if (!bookmark.isObject()) {
                    if (error) *error = text("工作区文本书签项无效。");
                    return false;
                }
                const QJsonObject value = bookmark.toObject();
                const QStringList keyList = value.keys();
                const QSet<QString> keys(keyList.cbegin(), keyList.cend());
                if (keys != QSet<QString>{QStringLiteral("number"),
                                          QStringLiteral("line")}) {
                    if (error) *error = text("工作区文本书签字段无效。");
                    return false;
                }
                const QJsonValue numberValue = value.value(QStringLiteral("number"));
                const int number = numberValue.toInt(-1);
                bool lineOk = false;
                const QString rawLine = value.value(QStringLiteral("line")).isString()
                    ? value.value(QStringLiteral("line")).toString() : QString();
                const quint64 line = rawLine.toULongLong(&lineOk, 10);
                if (!numberValue.isDouble() || number < 0 || number > 9
                    || numberValue.toDouble() != number || !lineOk || line == 0
                    || rawLine.startsWith(QLatin1Char('-'))
                    || numbers.contains(number) || lines.contains(line)) {
                    if (error) *error = text("工作区文本书签编号或行号无效。");
                    return false;
                }
                numbers.insert(number);
                lines.insert(line);
            }
        }

        if (entry.workflowId == QLatin1String("folder")
            || entry.workflowId == QLatin1String("foldersync")) {
            for (const char* optKey : {"folderIncludeHidden", "folderCompareEmptyDirs",
                                       "folderIgnoreDstHour", "folderCompareRules",
                                       "folderRulesIgnoreWs", "folderRulesIgnoreCase",
                                       "folderRulesIgnoreEol", "folderRulesIgnoreComments",
                                       "folderExpandArchives", "folderSyncBackup"}) {
                const QString key = QString::fromLatin1(optKey);
                const QJsonValue val = entry.state.value(key);
                if (!val.isUndefined()) {
                    if (!val.isBool()) {
                        if (error) *error = text("工作区文件夹隐藏/空目录选项参数无效。");
                        return false;
                    }
                    expectedKeys.insert(key);
                }
            }
            const QJsonValue quickFilterVal = entry.state.value(QStringLiteral("folderQuickFilter"));
            if (!quickFilterVal.isUndefined()) {
                if (!quickFilterVal.isString() || quickFilterVal.toString().size() > 1024) {
                    if (error) *error = text("工作区文件夹快速过滤参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("folderQuickFilter"));
            }
            const QJsonValue syncOpVal = entry.state.value(QStringLiteral("folderSyncOperation"));
            if (!syncOpVal.isUndefined()) {
                const int v = syncOpVal.toInt(-1);
                if (!syncOpVal.isDouble() || syncOpVal.toDouble() != v || v < 0 || v > 16) {
                    if (error) *error = text("工作区文件夹同步模式参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("folderSyncOperation"));
            }
        }

        if (entry.workflowId == QLatin1String("table")) {
            for (const char* sheetKey : {"tableLeftSheet", "tableRightSheet"}) {
                const QString key = QString::fromLatin1(sheetKey);
                const QJsonValue val = entry.state.value(key);
                if (!val.isUndefined()) {
                    if (!val.isString() || val.toString().size() > 512) {
                        if (error) *error = text("工作区表格工作表参数无效。");
                        return false;
                    }
                    expectedKeys.insert(key);
                }
            }
            for (const char* colRuleKey : {"tableColumnMapping", "tableColumnRules"}) {
                const QString key = QString::fromLatin1(colRuleKey);
                const QJsonValue val = entry.state.value(key);
                if (!val.isUndefined()) {
                    if (!val.isString() || val.toString().size() > 4096) {
                        if (error) *error = text("工作区表格列映射或列规则参数无效。");
                        return false;
                    }
                    expectedKeys.insert(key);
                }
            }
            for (const char* modeKey : {"tableMergeMode", "tableFormulaMode"}) {
                const QString key = QString::fromLatin1(modeKey);
                const QJsonValue val = entry.state.value(key);
                if (!val.isUndefined()) {
                    const int v = val.toInt(-1);
                    if (!val.isDouble() || val.toDouble() != v || v < 0 || v > 1) {
                        if (error) *error = text("工作区表格合并或公式模式参数无效。");
                        return false;
                    }
                    expectedKeys.insert(key);
                }
            }
        }

        if (entry.workflowId == QLatin1String("merge")) {
            const QJsonValue commentVal = entry.state.value(
                QStringLiteral("mergeIgnoreComments"));
            if (!commentVal.isUndefined()) {
                if (!commentVal.isBool()) {
                    if (error) *error = text("工作区三方合并注释规则参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("mergeIgnoreComments"));
            }
        }

        if (entry.workflowId == QLatin1String("image")) {
            const QJsonValue igEnVal = entry.state.value(QStringLiteral("imageIgnoreColorEnabled"));
            if (!igEnVal.isUndefined()) {
                if (!igEnVal.isBool()) {
                    if (error) *error = text("工作区图像忽略色开关参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("imageIgnoreColorEnabled"));
            }
            const QJsonValue igColorVal = entry.state.value(QStringLiteral("imageIgnoreColor"));
            if (!igColorVal.isUndefined()) {
                if (!igColorVal.isString()) {
                    if (error) *error = text("工作区图像忽略色值参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("imageIgnoreColor"));
            }
            const QJsonValue igTolVal = entry.state.value(QStringLiteral("imageIgnoreTolerance"));
            if (!igTolVal.isUndefined()) {
                const double v = igTolVal.toDouble(-1.0);
                if (!igTolVal.isDouble() || v != std::floor(v) || v < 0.0 || v > 255.0) {
                    if (error) *error = text("工作区图像忽略色容差参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("imageIgnoreTolerance"));
            }
            for (const char* offsetKey : {"imageOffsetX", "imageOffsetY"}) {
                const QString key = QString::fromLatin1(offsetKey);
                const QJsonValue val = entry.state.value(key);
                if (!val.isUndefined()) {
                    const int v = val.toInt(0);
                    if (!val.isDouble() || val.toDouble() != v || v < -4096 || v > 4096) {
                        if (error) *error = text("工作区图像偏移参数无效。");
                        return false;
                    }
                    expectedKeys.insert(key);
                }
            }
            for (const char* modeKey : {"imageDiffMode", "imageChannel"}) {
                const QString key = QString::fromLatin1(modeKey);
                const QJsonValue val = entry.state.value(key);
                if (!val.isUndefined()) {
                    const int v = val.toInt(-1);
                    if (!val.isDouble() || val.toDouble() != v || v < 0 || v > 8) {
                        if (error) *error = text("工作区图像模式参数无效。");
                        return false;
                    }
                    expectedKeys.insert(key);
                }
            }
            const QJsonValue zoomVal = entry.state.value(QStringLiteral("imageZoomPercent"));
            if (!zoomVal.isUndefined()) {
                const int v = zoomVal.toInt(-1);
                if (!zoomVal.isDouble() || zoomVal.toDouble() != v || v < 25 || v > 800) {
                    if (error) *error = text("工作区图像缩放参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("imageZoomPercent"));
            }
            const QJsonValue fitVal = entry.state.value(QStringLiteral("imageFitToWindow"));
            if (!fitVal.isUndefined()) {
                if (!fitVal.isBool()) {
                    if (error) *error = text("工作区图像适应窗口参数无效。");
                    return false;
                }
                expectedKeys.insert(QStringLiteral("imageFitToWindow"));
            }
        }

        const QStringList stateKeys = entry.state.keys();
        const QSet<QString> actualKeys(stateKeys.cbegin(), stateKeys.cend());
        if (actualKeys != expectedKeys) {
            if (error) {
                *error = text("工作区页面参数缺失或包含未知字段：") + entry.workflowId;
            }
            return false;
        }
    }
    return true;
}

bool CompareWindow::validateWorkspaceEntry(
    const bincompare::WorkspaceEntry& entry,
    QString* error) const
{
    bincompare::CompareWorkspace workspace;
    workspace.activeSessionId = entry.sessionId;
    workspace.entries.append(entry);
    return validateWorkspaceForWindow(workspace, error);
}

bool CompareWindow::applyWorkflowState(const QString& workflowId,
                                       QWidget* page,
                                       const QJsonObject& state,
                                       QString* error)
{
    if (auto* bin = qobject_cast<BinaryComparePage*>(page)) return bin->restoreState(state, error);
    if (auto* folder = qobject_cast<FolderCompareDialog*>(page)) return folder->restoreState(state, error);
    if (auto* table = qobject_cast<TableCompareDialog*>(page)) return table->restoreState(state, error);
    if (auto* image = qobject_cast<ImageCompareDialog*>(page)) return image->restoreState(state, error);
    if (auto* archive = qobject_cast<ArchiveCompareDialog*>(page)) return archive->restoreState(state, error);
    if (auto* executable = qobject_cast<ExecutableCompareDialog*>(page)) return executable->restoreState(state, error);
    if (auto* media = qobject_cast<MediaCompareDialog*>(page)) return media->restoreState(state, error);
    if (auto* registry = qobject_cast<RegistryCompareDialog*>(page)) return registry->restoreState(state, error);
    if (auto* textMerge = qobject_cast<TextMergeDialog*>(page)) return textMerge->restoreState(state, error);
    if (auto* folderMerge = qobject_cast<FolderMergeDialog*>(page)) return folderMerge->restoreState(state, error);
    if (!page) {
        if (error) *error = text("无法创建工作区页面：") + workflowId;
        return false;
    }

    if (workflowId == QLatin1String("text")) {
        workflowux::TextPageContract* textPage = textPageContract(page);
        if (!textPage) {
            if (error) *error = text("文本比较页面不支持会话恢复。");
            return false;
        }
        texttask::TextSessionState snapshot;
        snapshot.leftPath = state.value(QStringLiteral("textLeftPath")).toString();
        snapshot.rightPath = state.value(QStringLiteral("textRightPath")).toString();
        snapshot.options.ignoreWhitespace = state.value(
            QStringLiteral("textIgnoreWhitespace")).toBool();
        snapshot.options.ignoreLeadWs = state.value(
            QStringLiteral("textIgnoreLeadWs")).toBool(false);
        snapshot.options.ignoreInnerWs = state.value(
            QStringLiteral("textIgnoreInnerWs")).toBool(false);
        snapshot.options.ignoreTrailWs = state.value(
            QStringLiteral("textIgnoreTrailWs")).toBool(false);
        snapshot.options.ignoreCase = state.value(QStringLiteral("textIgnoreCase")).toBool();
        snapshot.options.compareEol = state.value(
            QStringLiteral("textCompareEol")).toBool(false);
        snapshot.options.ignoreComments = state.value(
            QStringLiteral("textIgnoreComments")).toBool(false);
        snapshot.options.orphansImportant = state.value(
            QStringLiteral("textOrphansImportant")).toBool(true);
        snapshot.options.hideMinor = state.value(
            QStringLiteral("textHideMinor")).toBool(true);
        const QString rawRegex = state.value(QStringLiteral("textIgnoreRegex")).toString();
        if (!rawRegex.trimmed().isEmpty()) {
            for (const QString& part : rawRegex.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
                const QString trimmed = part.trimmed();
                if (!trimmed.isEmpty()) snapshot.options.ignorePatterns.append(trimmed);
            }
        }
        const QString rawRepl = state.value(QStringLiteral("textReplacementRules")).toString();
        if (!rawRepl.trimmed().isEmpty()) {
            for (const QString& part : rawRepl.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
                const QString trimmed = part.trimmed();
                if (!trimmed.isEmpty()) snapshot.options.replacementRules.append(trimmed);
            }
        }
        snapshot.options.detectMovedBlocks = state.value(
            QStringLiteral("textDetectMovedBlocks")).toBool(false);
        const QJsonValue alignMode = state.value(QStringLiteral("textAlignMode"));
        if (alignMode.isString()) {
            snapshot.options.alignMode = textcompare::parseAlignMode(alignMode.toString());
        }
        const QJsonValue structuredFormat = state.value(QStringLiteral("textStructuredFormat"));
        if (structuredFormat.isString()) {
            snapshot.options.structuredFormat =
                textcompare::parseStructuredFormat(structuredFormat.toString());
        }
        const QJsonValue skewTolerance = state.value(QStringLiteral("textSkewTolerance"));
        if (!skewTolerance.isUndefined()) {
            snapshot.options.skewTolerance = qBound(1, skewTolerance.toInt(2000), 100000);
        }
        const QJsonValue useCloseness = state.value(QStringLiteral("textUseCloseness"));
        if (!useCloseness.isUndefined()) {
            snapshot.options.useCloseness = useCloseness.toBool(true);
        }
        const QJsonValue neverAlignDiffs = state.value(QStringLiteral("textNeverAlignDiffs"));
        if (!neverAlignDiffs.isUndefined()) {
            snapshot.options.neverAlignDiffs = neverAlignDiffs.toBool(false);
        }
        const QJsonValue maxDifferences = state.value(
            QStringLiteral("textMaxDifferences"));
        if (!maxDifferences.isUndefined()) {
            snapshot.options.maxDifferences = static_cast<quint64>(
                maxDifferences.toInt());
        }
        snapshot.options.stopAfterMaxDifferences = state.value(
            QStringLiteral("textStopAtMaxDifferences")).toBool();
        const QJsonValue leftInputOrigin = state.value(
            QStringLiteral("textLeftInputOrigin"));
        if (!leftInputOrigin.isUndefined()
            && !parseTextInputOrigin(leftInputOrigin, &snapshot.leftInputOrigin)) {
            if (error) *error = text("工作区文本左侧输入来源无效。");
            return false;
        }
        const QJsonValue rightInputOrigin = state.value(
            QStringLiteral("textRightInputOrigin"));
        if (!rightInputOrigin.isUndefined()
            && !parseTextInputOrigin(rightInputOrigin, &snapshot.rightInputOrigin)) {
            if (error) *error = text("工作区文本右侧输入来源无效。");
            return false;
        }
        for (const QJsonValue& bookmark : state.value(
                 QStringLiteral("textBookmarks")).toArray()) {
            const QJsonObject value = bookmark.toObject();
            snapshot.bookmarks.append(qMakePair(
                value.value(QStringLiteral("number")).toInt(),
                value.value(QStringLiteral("line")).toString().toULongLong()));
        }
        return textPage->restoreSessionState(snapshot, error);
    }
    if (error) *error = text("不支持恢复工作流：") + workflowId;
    return false;
}

bool CompareWindow::applyWorkspace(const bincompare::CompareWorkspace& workspace,
                                   QString* error)
{
    QVector<OpenSession> stagedSessions;
    for (const bincompare::WorkspaceEntry& entry : workspace.entries) {
        QWidget* page = createWorkflowPage(entry.workflowId);
        if (!page) {
            if (error) *error = text("无法创建工作区页面：") + entry.workflowId;
            for (const OpenSession& staged : stagedSessions) {
                delete staged.page;
            }
            return false;
        }
        if (!applyWorkflowState(entry.workflowId, page, entry.state, error)) {
            delete page;
            for (const OpenSession& staged : stagedSessions) {
                delete staged.page;
            }
            return false;
        }
        if (entry.workflowId == QLatin1String("text")) {
            static_cast<TextCompareDialog*>(page)->setSessionOrigin(
                texttask::TextSessionOrigin::WorkspaceRestore);
        }
        QJsonObject restoredState = entry.state;
        if (entry.workflowId == QLatin1String("text")
            && !restoredState.contains(QStringLiteral("textBookmarks"))) {
            restoredState.insert(QStringLiteral("textBookmarks"), QJsonArray());
        }
        OpenSession session;
        session.sessionId = entry.sessionId;
        session.workflowId = entry.workflowId;
        session.title = entry.title;
        session.page = page;
        session.state = restoredState;
        session.baselineState = restoredState;
        session.locked = entry.locked;
        session.dirty = false;
        stagedSessions.append(session);
    }

    clearOpenSessions();
    for (const OpenSession& session : stagedSessions) {
        addSession(session.sessionId,
                   session.workflowId,
                   session.title,
                   session.page,
                   session.state,
                   false,
                   session.locked);
    }

    if (isMaximized()) {
        showNormal();
    }
    resize(workspace.windowWidth, workspace.windowHeight);
    move(workspace.windowX, workspace.windowY);
    if (workspace.maximized) {
        showMaximized();
    }

    if (workspace.activeSessionId == QLatin1String("workbench")) {
        showWorkbench();
    } else {
        const int index = sessionIndex(workspace.activeSessionId);
        if (!activateSession(index)) {
            if (error) *error = text("无法激活工作区会话：")
                + workspace.activeSessionId;
            return false;
        }
    }
    return true;
}

bool CompareWindow::hasRunningTask() const
{
    for (const OpenSession& session : sessions_) {
        if (taskRunning(session)) {
            return true;
        }
    }
    return false;
}

bool CompareWindow::saveWorkspaceFile(const QString& path, QString* error)
{
    if (hasRunningTask()) {
        if (error) *error = text("当前任务正在运行，不能保存稳定工作区。");
        return false;
    }
    const bincompare::CompareWorkspace workspace = currentWorkspace();
    if (!validateWorkspaceForWindow(workspace, error)) {
        return false;
    }
    if (!bincompare::saveCompareWorkspace(path, workspace, error)) {
        return false;
    }
    for (int index = 0; index < sessions_.size(); ++index) {
        sessions_[index].baselineState = sessions_.at(index).state;
        sessions_[index].dirty = false;
        updateSessionTab(index);
    }
    return true;
}

bool CompareWindow::loadWorkspaceFile(const QString& path, QString* error)
{
    if (hasRunningTask()) {
        if (error) *error = text("当前任务正在运行，不能载入工作区。");
        return false;
    }
    bincompare::CompareWorkspace workspace;
    if (!bincompare::loadCompareWorkspace(path, &workspace, error)
        || !validateWorkspaceForWindow(workspace, error)) {
        return false;
    }
    captureSessionState(activeSessionIndex());
    int dirtyCount = 0;
    bool hasBinaryEdits = false;
    for (const OpenSession& session : sessions_) {
        if (const auto* bin = qobject_cast<BinaryComparePage*>(session.page)) {
            if (bin->hasUnsavedEdits()) {
                hasBinaryEdits = true;
            }
        }
        if (session.dirty || pageHasUnsavedEdits(session)) {
            ++dirtyCount;
        }
    }
    if ((dirtyCount > 0 || hasBinaryEdits)
        && QMessageBox::question(
               this,
               text("载入工作区"),
               text("载入会关闭当前 %1 个未保存会话（参数或文本修改）%2。继续并放弃这些修改吗？")
                   .arg(dirtyCount)
                   .arg(hasBinaryEdits ? text("，以及未保存的字节修改") : QString()),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) != QMessageBox::Yes) {
        if (error) error->clear();
        return false;
    }
    return applyWorkspace(workspace, error);
}

void CompareWindow::saveWorkspaceAs()
{
    const QString path = QFileDialog::getSaveFileName(
        this,
        text("保存完整工作区"),
        text("compare-workspace.bfcworkspace"),
        text("Compare 工作区 (*.bfcworkspace)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!saveWorkspaceFile(path, &error)) {
        QMessageBox::warning(this, text("保存工作区失败"), error);
        return;
    }
    showStatus(text("完整工作区已保存：") + path, 10000);
}

void CompareWindow::loadWorkspace()
{
    const QString path = QFileDialog::getOpenFileName(
        this,
        text("载入完整工作区"),
        QString(),
        text("Compare 工作区 (*.bfcworkspace);;所有文件 (*.*)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!loadWorkspaceFile(path, &error)) {
        if (!error.isEmpty()) {
            QMessageBox::warning(this, text("载入工作区失败"), error);
        }
        return;
    }
    showStatus(text("完整工作区已恢复：") + path, 10000);
}

void CompareWindow::showFolderCompare()
{
    openSession(QStringLiteral("folder"));
}

void CompareWindow::showTextCompare()
{
    openSession(QStringLiteral("text"));
}

void CompareWindow::showClipboardCompare()
{
    openSession(QStringLiteral("text"));
    const int idx = activeSessionIndex();
    if (idx < 0 || idx >= sessions_.size()) {
        return;
    }
    if (auto* page = qobject_cast<TextCompareDialog*>(sessions_.at(idx).page)) {
        page->enterClipboardMode();
    }
}

void CompareWindow::showTextMerge()
{
    openSession(QStringLiteral("merge"));
}

void CompareWindow::showFolderMerge()
{
    openSession(QStringLiteral("foldermerge"));
}

void CompareWindow::showImageCompare()
{
    openSession(QStringLiteral("image"));
}

void CompareWindow::showArchiveCompare()
{
    openSession(QStringLiteral("archive"));
}

void CompareWindow::showTableCompare()
{
    openSession(QStringLiteral("table"));
}

void CompareWindow::showExecutableCompare()
{
    openSession(QStringLiteral("executable"));
}

void CompareWindow::showMediaCompare()
{
    openSession(QStringLiteral("media"));
}

void CompareWindow::showRegistryCompare()
{
    openSession(QStringLiteral("registry"));
}

void CompareWindow::openFolderFiles(const QString& leftPath, const QString& rightPath)
{
    FolderCompareDialog* folder = qobject_cast<FolderCompareDialog*>(sender());
    if (!folder && workflowStack_) {
        folder = qobject_cast<FolderCompareDialog*>(workflowStack_->currentWidget());
    }
    QString parentId;
    QString relPath;
    if (folder) {
        for (const OpenSession& s : sessions_) {
            if (s.page == folder) {
                parentId = s.sessionId;
                break;
            }
        }
        const FolderCompareDialog::FileItem item = folder->findFile(leftPath, rightPath);
        relPath = item.relPath;
    }
    if (relPath.isEmpty()) {
        const QString p = !leftPath.isEmpty() ? leftPath : rightPath;
        relPath = QFileInfo(p).fileName();
    }
    if (!parentId.isEmpty() && !relPath.isEmpty()) {
        const int existing = childIndex(parentId, relPath);
        if (existing >= 0) {
            activateSession(existing);
            showStatus(text("已切换到已打开的子会话：%1").arg(sessions_.at(existing).title), 5000);
            return;
        }
    }

    openRoutedFiles(leftPath, rightPath, text("文件夹比较"), parentId, relPath);
}

void CompareWindow::openFolderAsText(const QString& leftPath, const QString& rightPath)
{
    FolderCompareDialog* folder = qobject_cast<FolderCompareDialog*>(sender());
    if (!folder && workflowStack_) {
        folder = qobject_cast<FolderCompareDialog*>(workflowStack_->currentWidget());
    }
    QString parentId;
    QString relPath;
    if (folder) {
        for (const OpenSession& s : sessions_) {
            if (s.page == folder) {
                parentId = s.sessionId;
                break;
            }
        }
        relPath = folder->findFile(leftPath, rightPath).relPath;
    }
    if (relPath.isEmpty()) {
        const QString p = !leftPath.isEmpty() ? leftPath : rightPath;
        relPath = QFileInfo(p).fileName();
    }
    openSession(QStringLiteral("text"));
    auto* td = qobject_cast<TextCompareDialog*>(workflowStack_->currentWidget());
    if (!td) {
        return;
    }
    if (leftPath.isEmpty() != rightPath.isEmpty()) {
        const bool isRight = leftPath.isEmpty();
        td->previewSingleSide(isRight, isRight ? rightPath : leftPath);
    } else {
        td->openPair(leftPath, rightPath);
    }
    if (!parentId.isEmpty()) {
        bindChild(activeSessionIndex(), parentId, relPath, leftPath, rightPath);
    }
}

void CompareWindow::openArchiveFiles(const QString& leftPath, const QString& rightPath)
{
    openRoutedFiles(leftPath, rightPath, text("压缩包比较"));
}

void CompareWindow::openTextOffsets(const QString& leftPath,
                                    const QString& rightPath,
                                    quint64 offsetA,
                                    quint64 offsetB)
{
    if (auto* bin = ensureBinaryPage()) {
        bin->openAtOffsets(leftPath, rightPath, offsetA, offsetB);
    }
}

void CompareWindow::saveActiveOrSession()
{
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    if (auto* td = qobject_cast<TextCompareDialog*>(current)) {
        if (td->hasUnsavedChanges()) {
            td->saveDirty();
            return;
        }
    } else if (auto* md = qobject_cast<TextMergeDialog*>(current)) {
        if (md->hasUnsavedChanges()) {
            md->saveResult();
            return;
        }
    } else if (auto* bin = qobject_cast<BinaryComparePage*>(current)) {
        if (bin->hasUnsavedEdits()) {
            bin->saveAllEdits();
            return;
        }
    }
    saveSession();
}


bool CompareWindow::isDarkTheme() const
{
    return apptheme::isDark();
}

QString CompareWindow::themeMode() const
{
    return apptheme::modeKey(apptheme::currentMode());
}

QString CompareWindow::accentHex() const
{
    return apptheme::accentColor(apptheme::isDark()).name();
}

QString CompareWindow::accentSoftHex() const
{
    return apptheme::accentSoftColor(apptheme::isDark()).name();
}

QString CompareWindow::accentFgHex() const
{
    QString hex = apptheme::accentColor(apptheme::isDark()).name();
    if (hex.startsWith(QLatin1Char('#'))) hex.remove(0, 1);
    return hex;
}

void CompareWindow::openCmdPalette()
{
    showCmdPalette();
}

void CompareWindow::showCmdPalette()
{
    QVector<CmdItem> items;
    const auto addWorkflow = [&](const QString& id, const QString& title,
                                 const QString& kw, apptheme::IconId icon,
                                 const QString& shortcut = QString()) {
        items.append({id, title, text("新建会话"), kw, shortcut, icon,
                      [this, id]() { launchWorkflow(id); }});
    };
    addWorkflow(QStringLiteral("text"), text("文本比较"), QStringLiteral("wb text txt code"),
                apptheme::IconId::TextCompare, QStringLiteral("Ctrl+Shift+T"));
    addWorkflow(QStringLiteral("clipboard"), text("剪贴板即时比较"), QStringLiteral("jtb clip clipboard"),
                apptheme::IconId::Clipboard, QStringLiteral("Ctrl+Shift+C"));
    addWorkflow(QStringLiteral("folder"), text("文件夹比较"), QStringLiteral("wjj dir folder"),
                apptheme::IconId::FolderCompare, QStringLiteral("Ctrl+Shift+D"));
    addWorkflow(QStringLiteral("binary"), text("二进制比较"), QStringLiteral("ejz bin hex binary"),
                apptheme::IconId::Binary);
    addWorkflow(QStringLiteral("image"), text("图像比较"), QStringLiteral("tx tp image png jpg"),
                apptheme::IconId::ImageCompare, QStringLiteral("Ctrl+Shift+I"));
    addWorkflow(QStringLiteral("table"), text("表格比较"), QStringLiteral("bg csv xlsx html table"),
                apptheme::IconId::TableCompare, QStringLiteral("Ctrl+Shift+B"));
    addWorkflow(QStringLiteral("merge"), text("三方文本合并"), QStringLiteral("hb merge 3way"),
                apptheme::IconId::TextMerge, QStringLiteral("Ctrl+Shift+G"));
    addWorkflow(QStringLiteral("foldermerge"), text("文件夹合并"), QStringLiteral("wjjhb folder merge"),
                apptheme::IconId::FolderMerge, QStringLiteral("Ctrl+Shift+F"));
    addWorkflow(QStringLiteral("archive"), text("ZIP / ZIP64 比较"), QStringLiteral("ysb zip tar gz 7z rar archive"),
                apptheme::IconId::ArchiveCompare, QStringLiteral("Ctrl+Shift+Z"));
    addWorkflow(QStringLiteral("executable"), text("EXE / DLL 版本比较"), QStringLiteral("exe dll pe"),
                apptheme::IconId::ExecutableCompare, QStringLiteral("Ctrl+Shift+V"));
    addWorkflow(QStringLiteral("media"), text("媒体标签比较"), QStringLiteral("mt media audio video"),
                apptheme::IconId::MediaCompare, QStringLiteral("Ctrl+Shift+M"));
    addWorkflow(QStringLiteral("registry"), text("注册表导出比较"), QStringLiteral("zcb reg registry"),
                apptheme::IconId::RegistryCompare, QStringLiteral("Ctrl+Shift+R"));

    const QVariantList saved = savedSessionEntries();
    for (int i = 0; i < saved.size() && i < 8; ++i) {
        const QVariantMap entry = saved.at(i).toMap();
        const QString title = entry.value(QStringLiteral("title")).toString();
        items.append({QStringLiteral("saved_%1").arg(i), title, text("已保存会话"),
                      entry.value(QStringLiteral("leftPath")).toString() + QLatin1Char(' ')
                          + entry.value(QStringLiteral("rightPath")).toString(),
                      QString(), apptheme::IconId::Sessions,
                      [this, i]() { openHomeSession(QStringLiteral("saved"), i); }});
    }
    const QVariantList autoSaved = savedEntries();
    for (int i = 0; i < autoSaved.size() && i < 5; ++i) {
        const QVariantMap entry = autoSaved.at(i).toMap();
        const QString title = entry.value(QStringLiteral("title")).toString();
        items.append({QStringLiteral("auto_%1").arg(i), title, text("最近会话"),
                      entry.value(QStringLiteral("leftPath")).toString() + QLatin1Char(' ')
                          + entry.value(QStringLiteral("rightPath")).toString(),
                      QString(), apptheme::IconId::Sessions,
                      [this, i]() { openHomeSession(QStringLiteral("auto"), i); }});
    }

    items.append({QStringLiteral("home"), text("返回现代主页"), text("导航"),
                  QStringLiteral("zy home start"), QString(), apptheme::IconId::Home,
                  [this]() { showWorkbench(); }});
    items.append({QStringLiteral("new_window"), text("新建独立窗口"), text("窗口"),
                  QStringLiteral("xjck new window"), QStringLiteral("Ctrl+N"), apptheme::IconId::Sessions,
                  [this]() { openNewWindow(); }});
    if (activeSessionIndex() >= 0) {
        const int curIdx = activeSessionIndex();
        items.append({QStringLiteral("detach_tab"), text("将当前标签移出到独立新窗口"), text("窗口"),
                      QStringLiteral("bq detach tear out window"), QString(), apptheme::IconId::Sessions,
                      [this, curIdx]() { detachSessionToNewWindow(curIdx); }});
    }
    for (int i = 0; i < sessions_.size(); ++i) {
        const OpenSession& s = sessions_.at(i);
        items.append({QStringLiteral("tab_%1").arg(i),
                      text("切换标签：%1").arg(s.title), text("已打开标签"),
                      s.workflowId + QLatin1Char(' ') + s.title, QString(), apptheme::IconId::Sessions,
                      [this, i]() { activateSession(i); }});
    }
    items.append({QStringLiteral("settings"), text("打开设置"), text("外观与配置"),
                  QStringLiteral("sz settings font theme"), QString(), apptheme::IconId::Settings,
                  [this]() { showSettings(); }});
    items.append({QStringLiteral("theme_system"), text("主题：跟随 Windows 系统"), text("外观与配置"),
                  QStringLiteral("zt xt theme system"), QString(), apptheme::IconId::Monitor,
                  [this]() { setThemeMode(QStringLiteral("system")); }});
    items.append({QStringLiteral("theme_light"), text("主题：切换为现代浅色"), text("外观与配置"),
                  QStringLiteral("zt qs light"), QString(), apptheme::IconId::Sun,
                  [this]() { setThemeMode(QStringLiteral("light")); }});
    items.append({QStringLiteral("theme_dark"), text("主题：切换为现代深色"), text("外观与配置"),
                  QStringLiteral("zt ss dark"), QString(), apptheme::IconId::Moon,
                  [this]() { setThemeMode(QStringLiteral("dark")); }});

    if (nextFileAction_ && nextFileAction_->isEnabled()) {
        items.append({QStringLiteral("child_next"), text("下一差异文件（父文件夹）"), text("子会话导航"),
                      QStringLiteral("xy next file diff folder"), QStringLiteral("Ctrl+M"),
                      apptheme::IconId::NextDiff,
                      [this]() { stepChildFile(1); }});
        items.append({QStringLiteral("child_prev"), text("上一差异文件（父文件夹）"), text("子会话导航"),
                      QStringLiteral("sy prev file diff folder"), QStringLiteral("Ctrl+Alt+M"),
                      apptheme::IconId::PrevDiff,
                      [this]() { stepChildFile(-1); }});
        items.append({QStringLiteral("child_parent"), text("返回父文件夹"), text("子会话导航"),
                      QStringLiteral("fh parent folder back"), QStringLiteral("Alt+Up"),
                      apptheme::IconId::FolderCompare,
                      [this]() { gotoParentFolder(); }});
    }
    if (copyRightNextAction_ && copyRightNextAction_->isEnabled()) {
        items.append({QStringLiteral("child_copy_right"), text("复制到右侧并打开下一差异文件"), text("子会话导航"),
                      QStringLiteral("fz copy right next"), QStringLiteral("Alt+Shift+R"),
                      apptheme::IconId::CopyRight,
                      [this]() { copyChildAndNext(true); }});
    }
    if (copyLeftNextAction_ && copyLeftNextAction_->isEnabled()) {
        items.append({QStringLiteral("child_copy_left"), text("复制到左侧并打开下一差异文件"), text("子会话导航"),
                      QStringLiteral("fz copy left next"), QStringLiteral("Alt+Shift+L"),
                      apptheme::IconId::CopyLeft,
                      [this]() { copyChildAndNext(false); }});
    }
    if (viewRecompareAction_ && viewRecompareAction_->isEnabled()) {
        items.append({QStringLiteral("recompare"), text("重新比较当前会话"), text("当前页命令"),
                      QStringLiteral("cx recompare refresh"), QStringLiteral("F5"),
                      apptheme::IconId::Reload,
                      [this]() { viewRecompareAction_->trigger(); }});
    }
    if (workflowStack_ && workflowStack_->currentWidget() != workbenchPage_) {
        items.append({QStringLiteral("print_preview"), text("打印预览当前比较结果"), text("打印与导出"),
                      QStringLiteral("dy print preview report"), QStringLiteral("Ctrl+P"),
                      apptheme::IconId::File,
                      [this]() { printActivePage(false); }});
        items.append({QStringLiteral("export_pdf"), text("导出当前比较结果为 PDF"), text("打印与导出"),
                      QStringLiteral("dc pdf export report"), QString(),
                      apptheme::IconId::Save,
                      [this]() { printActivePage(true); }});
    }

    CmdPalette* palette = new CmdPalette(this);
    palette->setAttribute(Qt::WA_DeleteOnClose);
    palette->setItems(items);
    palette->openCentered(this);
}

void CompareWindow::setThemeMode(const QString& mode)
{
    apptheme::setMode(apptheme::parseMode(mode));
    applyStyle();
}

void CompareWindow::printActivePage(bool exportPdf)
{
    QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
    if (!current || current == workbenchPage_) {
        return;
    }
    if (auto* page = qobject_cast<BinaryComparePage*>(current)) {
        exportPdf ? page->promptExportPdf() : page->printPreview();
        return;
    }
    if (auto* page = qobject_cast<TextCompareDialog*>(current)) {
        exportPdf ? page->promptExportPdf() : page->printPreview();
        return;
    }
    if (auto* page = qobject_cast<FolderCompareDialog*>(current)) {
        exportPdf ? page->promptExportPdf() : page->printPreview();
        return;
    }
    if (auto* page = qobject_cast<TableCompareDialog*>(current)) {
        exportPdf ? page->promptExportPdf() : page->printPreview();
        return;
    }
    if (auto* page = qobject_cast<ImageCompareDialog*>(current)) {
        exportPdf ? page->promptExportPdf() : page->printPreview();
        return;
    }
    if (auto* page = qobject_cast<ArchiveCompareDialog*>(current)) {
        exportPdf ? page->promptExportPdf() : page->printPreview();
        return;
    }
    if (auto* page = qobject_cast<ExecutableCompareDialog*>(current)) {
        exportPdf ? page->promptExportPdf() : page->printPreview();
        return;
    }
    if (auto* page = qobject_cast<MediaCompareDialog*>(current)) {
        exportPdf ? page->promptExportPdf() : page->printPreview();
        return;
    }
    if (auto* page = qobject_cast<RegistryCompareDialog*>(current)) {
        exportPdf ? page->promptExportPdf() : page->printPreview();
        return;
    }
    if (auto* page = qobject_cast<TextMergeDialog*>(current)) {
        exportPdf ? page->promptExportPdf() : page->printPreview();
        return;
    }
    if (auto* page = qobject_cast<FolderMergeDialog*>(current)) {
        exportPdf ? page->promptExportPdf() : page->printPreview();
        return;
    }
    QMessageBox::information(this, text(exportPdf ? "导出 PDF" : "打印预览"),
                             text("当前视图暂不支持直接打印或导出 PDF，可使用页面内的报告导出功能。"));
}

void CompareWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    ensureNativeFrame();
    if (titleBar_) {
        titleBar_->setMaximized(isMaximized());
    }
}

void CompareWindow::applyStyle()
{
    const bool dark = apptheme::isDark();
    QPixmapCache::clear();
    if (qApp) {
        qApp->setPalette(apptheme::buildPalette(dark));
    }
    setStyleSheet(apptheme::buildStyleSheet(dark));
    ensureNativeFrame();
    if (titleBar_) {
        titleBar_->setDark(dark);
        titleBar_->setMaximized(isMaximized());
    }
    if (classicMenuBar_) {
        classicMenuBar_->update();
    }

    if (sessionTabs_) {
        for (int i = 0; i < sessionTabs_->count(); ++i) {
            if (QWidget* btn = sessionTabs_->tabButton(i, QTabBar::RightSide)) {
                btn->update();
            }
        }
        sessionTabs_->update();
    }

    for (const OpenSession& entry : sessions_) {
        if (auto* wfPage = dynamic_cast<IWorkflowPage*>(entry.page)) {
            wfPage->applyPreferences();
        }
    }
    workflowux::refreshCustomShortcuts(this);
    const QList<QAbstractItemView*> itemViews = findChildren<QAbstractItemView*>();
    for (QAbstractItemView* iv : itemViews) {
        if (iv->viewport()) iv->viewport()->update();
    }

    emit themeChanged();
}
