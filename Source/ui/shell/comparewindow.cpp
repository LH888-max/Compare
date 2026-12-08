#include "comparewindow.h"

#include "apptheme.h"
#include "iworkflowpage.h"
#include "preferencesbus.h"
#include "appversion.h"
#include "cmdpalette.h"
#include "binarysession.h"
#include "binaryreport.h"
#include "binaryreportdialog.h"
#include "comparesession.h"
#include "compareworkspace.h"
#include "comparethread.h"
#include "diffoverviewwidget.h"
#include "filereplacethread.h"
#include "filesearchthread.h"
#include "foldercomparedialog.h"
#include "foldermergedialog.h"
#include "helpdialog.h"
#include "hexviewwidget.h"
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
#include "responsivecommandbar.h"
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
const quint64 kBinaryRecompareLimit = 4ull * 1024ull * 1024ull;
const int kBinaryRecompareMs = 350;
const qint64 kBinaryProgressMs = 100;

bincompare::BinaryInputSide dropTargetSide(QWidget* target,
                                                     const QWidget* owner)
{
    QWidget* current = target;
    while (current && current != owner) {
        const QVariant value = current->property("binaryInputSide");
        if (value.isValid()) {
            const int side = value.toInt();
            if (side == static_cast<int>(bincompare::BinaryInputSide::Left)) {
                return bincompare::BinaryInputSide::Left;
            }
            if (side == static_cast<int>(bincompare::BinaryInputSide::Right)) {
                return bincompare::BinaryInputSide::Right;
            }
        }
        current = current->parentWidget();
    }
    return bincompare::BinaryInputSide::Neutral;
}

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

QLineEdit* makeEdit(QWidget* parent, const QString& value)
{
    QLineEdit* edit = new QLineEdit(parent);
    edit->setText(value);
    edit->setMinimumHeight(27);
    return edit;
}

} // namespace

CompareWindow::CompareWindow(QWidget* parent)
    : QMainWindow(parent),
      leftFileEdit_(new QLineEdit(this)),
      rightFileEdit_(new QLineEdit(this)),
      leftStartEdit_(makeEdit(this, text("0"))),
      rightStartEdit_(makeEdit(this, text("0"))),
      compareLengthEdit_(makeEdit(this, text("0"))),
      lineBytesEdit_(makeEdit(this, text("16"))),
      blockSizeEdit_(makeEdit(this, text("64"))),
      maxDiffEdit_(makeEdit(this, text("2000"))),
      showAllDiffCheck_(new QCheckBox(text("显示全部差异段"), this)),
      stopAtMaxCheck_(new QCheckBox(text("达到差异上限后停止扫描"), this)),
      leftFileButton_(new QPushButton(text("浏览..."), this)),
      rightFileButton_(new QPushButton(text("浏览..."), this)),
      startButton_(new QPushButton(text("重新比较"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      progressBar_(nullptr),
      statusLabel_(nullptr),
      comparedLabel_(nullptr),
      speedLabel_(nullptr),
      diffCountLabel_(nullptr),
      elapsedLabel_(nullptr),
      leftPaneInfoLabel_(new QLabel(this)),
      rightPaneInfoLabel_(new QLabel(this)),
      diffOverview_(new DiffOverviewWidget(this)),
      leftHexEdit_(new HexViewWidget(this)),
      rightHexEdit_(new HexViewWidget(this)),
      swapAction_(new QAction(text("左右互换"), this)),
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
      jumpAction_(new QAction(text("跳转到偏移"), this)),
      viewReportAction_(new QAction(text("查看差异报告"), this)),
      exportAction_(new QAction(text("导出差异报告"), this)),
      findAction_(new QAction(text("查找字节/文本"), this)),
      findNextAction_(new QAction(text("查找下一个"), this)),
      findPreviousAction_(new QAction(text("查找上一个"), this)),
      replaceAction_(new QAction(text("替换当前匹配"), this)),
      replaceAllAction_(new QAction(text("全部替换当前搜索"), this)),
      toggleBookmarkAction_(new QAction(text("切换书签"), this)),
      previousBookmarkAction_(new QAction(text("上一个书签"), this)),
      nextBookmarkAction_(new QAction(text("下一个书签"), this)),
      clearBookmarksAction_(new QAction(text("清空书签"), this)),
      differencesOnlyAction_(new QAction(text("仅显示差异"), this)),
      saveLeftEditsAction_(new QAction(text("保存左侧字节修改"), this)),
      saveRightEditsAction_(new QAction(text("保存右侧字节修改"), this)),
      insertByteAction_(new QAction(text("插入 00 字节"), this)),
      deleteByteAction_(new QAction(text("删除当前字节"), this)),
      undoEditAction_(new QAction(text("撤销字节修改"), this)),
      redoEditAction_(new QAction(text("重做字节修改"), this)),
      workbenchAction_(new QAction(text("主页"), this)),
      viewRecompareAction_(new QAction(text("重新比较"), this)),
      nextFileAction_(new QAction(text("下一差异文件"), this)),
      prevFileAction_(new QAction(text("上一差异文件"), this)),
      parentDirAction_(new QAction(text("返回父文件夹"), this)),
      copyRightNextAction_(new QAction(text("复制到右侧并打开下一差异文件"), this)),
      copyLeftNextAction_(new QAction(text("复制到左侧并打开下一差异文件"), this)),
      sessionTabs_(0),
      workflowStack_(0),
      workbenchPage_(0),
      binaryPage_(0),
      binaryRecompareTimer_(new QTimer(this)),
      binaryRecompareTempDir_(0),
      compareThread_(0),
      searchThread_(0),
      replaceThread_(0),
      lastReportStatus_(binaryreport::Running),
      lastSizeA_(0),
      lastSizeB_(0),
      lastTotalBytes_(0),
      lastBytesCompared_(0),
      lastElapsedMs_(0),
      lastProgressMs_(-1),
      lastSizeDifferent_(false),
      lastMaxDifferencesReached_(false),
      searchBaseOffset_(0),
      searchEndOffset_(0),
      lastSearchOffset_(0),
      searchTargetLeft_(true),
      hasSearchResult_(false),
      currentLogicalOffset_(0),
      hasCurrentLogicalOffset_(false),
      synchronizingScroll_(false),
      restoreBookmarks_(false),
      recompareAfterReplace_(false),
      binaryResultStale_(false),
      binaryUsesEdits_(false),
      synchronizingSessionTabs_(false),
      restoringSessionState_(false),
      closePending_(false),
      statusRestoreTimer_(new QTimer(this))
{
    auto* binaryStatus = new workflowux::ShellStatus(
        text("请选择左右两个二进制文件"), this);
    progressBar_ = binaryStatus->progressBar();
    statusLabel_ = binaryStatus->messageLabel();
    comparedLabel_ = binaryStatus->addMetric(text("已比对"), text("-"));
    speedLabel_ = binaryStatus->addMetric(text("速度"), text("-"));
    diffCountLabel_ = binaryStatus->addMetric(text("差异"), text("0"));
    elapsedLabel_ = binaryStatus->addMetric(text("耗时"), text("0 s"));
    qApp->installEventFilter(this);
    qRegisterMetaType<QVector<bincompare::DifferenceRange> >("QVector<bincompare::DifferenceRange>");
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

    leftFileEdit_->setPlaceholderText(text("选择左侧文件 A"));
    rightFileEdit_->setPlaceholderText(text("选择右侧文件 B"));
    stopAtMaxCheck_->setChecked(false);
    showAllDiffCheck_->setChecked(false);
    leftStartEdit_->setObjectName(text("binaryStartOffsetA"));
    rightStartEdit_->setObjectName(text("binaryStartOffsetB"));
    compareLengthEdit_->setObjectName(text("binaryCompareLength"));
    lineBytesEdit_->setObjectName(text("binaryLineBytes"));
    blockSizeEdit_->setObjectName(text("binaryBlockSizeMb"));
    maxDiffEdit_->setObjectName(text("maxDifferences"));
    showAllDiffCheck_->setObjectName(text("showAllDifferences"));
    stopAtMaxCheck_->setObjectName(text("stopAtMaxDifferences"));

    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    progressBar_->setTextVisible(true);
    progressBar_->setMinimumHeight(22);
    progressBar_->setFormat(text("进度 0% · 等待比较"));
    progressBar_->setObjectName(QStringLiteral("binaryProgressBar"));
    comparedLabel_->setObjectName(QStringLiteral("binaryComparedLabel"));
    speedLabel_->setObjectName(QStringLiteral("binarySpeedLabel"));
    diffCountLabel_->setObjectName(QStringLiteral("binaryDiffCountLabel"));
    elapsedLabel_->setObjectName(QStringLiteral("binaryElapsedLabel"));

    QAction* openLeftAction = new QAction(text("打开左侧"), this);
    QAction* openRightAction = new QAction(text("打开右侧"), this);
    QAction* startAction = new QAction(text("重新比较"), this);
    QAction* cancelAction = new QAction(text("取消"), this);
    binaryStartAction_ = startAction;
    binaryCancelAction_ = cancelAction;
    connect(startAction, &QAction::changed, startButton_, [this]() {
        startButton_->setEnabled(binaryStartAction_->isEnabled());
    });
    connect(cancelAction, &QAction::changed, cancelButton_, [this]() {
        cancelButton_->setEnabled(binaryCancelAction_->isEnabled());
    });
    QAction* nextAction = new QAction(text("下一处"), this);
    QAction* previousAction = new QAction(text("上一处"), this);
    QAction* reloadAction = new QAction(text("重新比较"), this);
    connect(startAction, &QAction::enabledChanged, reloadAction, &QAction::setEnabled);
    QAction* allAction = new QAction(text("全部"), this);
    QAction* rulesAction = new QAction(text("规则"), this);
    QAction* formatAction = new QAction(text("格式"), this);
    QAction* helpAction = new QAction(text("使用帮助"), this);
    QAction* aboutAction = new QAction(text("关于 Compare"), this);
    QAction* settingsAction = new QAction(text("设置"), this);
    for (QAction* binaryAction : {openLeftAction, openRightAction, startAction,
                                  cancelAction, nextAction, previousAction, reloadAction,
                                  allAction, rulesAction, formatAction,
                                  swapAction_, jumpAction_,
                                  viewReportAction_, exportAction_, findAction_,
                                  findNextAction_, findPreviousAction_, replaceAction_,
                                  replaceAllAction_, toggleBookmarkAction_,
                                  previousBookmarkAction_, nextBookmarkAction_,
                                  clearBookmarksAction_, differencesOnlyAction_,
                                  saveLeftEditsAction_, saveRightEditsAction_,
                                  insertByteAction_, deleteByteAction_, undoEditAction_,
                                  redoEditAction_}) {
        binaryAction->setProperty("binaryOnlyAction", true);
    }
    const auto describeAction = [](QAction* action, const QString& objectName,
                                   const QString& description) {
        action->setObjectName(objectName);
        action->setToolTip(description);
        action->setStatusTip(description);
        action->setWhatsThis(description);
    };
    describeAction(openLeftAction, QStringLiteral("binaryOpenLeftAction"),
                   text("打开或替换左侧文件。"));
    describeAction(openRightAction, QStringLiteral("binaryOpenRightAction"),
                   text("打开或替换右侧文件。"));
    describeAction(startAction, QStringLiteral("binaryStartAction"),
                   text("按当前路径和规则重新比较；选择两个文件后会自动比较，也可按 F5。"));
    describeAction(cancelAction, QStringLiteral("binaryCancelAction"),
                   text("取消正在运行的后台比较；空闲时不会关闭窗口。"));
    describeAction(previousAction, QStringLiteral("binaryPreviousDifferenceAction"),
                   text("定位到上一处已保留差异；也可按 F7。"));
    describeAction(nextAction, QStringLiteral("binaryNextDifferenceAction"),
                   text("定位到下一处已保留差异；也可按 F8。"));
    describeAction(reloadAction, QStringLiteral("binaryRecompareAction"),
                   text("重新比较当前左右文件；也可按 F5。"));
    describeAction(allAction, QStringLiteral("binaryAllAction"),
                   text("显示全部已保留的二进制比较内容。"));
    describeAction(rulesAction, QStringLiteral("binaryRulesAction"),
                   text("规则仅包括比较范围、读取块和差异保留策略；不提供内容转换或完整文件格式表达式。"));
    describeAction(formatAction, QStringLiteral("binaryFormatAction"),
                   text("设置每行显示 1–256 字节；不改变文件内容或比较语义。"));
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
        if (current == binaryPage_) {
            startCompare();
        } else {
            startWorkflowCompare(current);
        }
    });
    QShortcut* focusPathSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+L")), this);
    focusPathSc->setContext(Qt::WindowShortcut);
    connect(focusPathSc, &QShortcut::activated, this, [this]() {
        QWidget* current = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
        if (!current || current == workbenchPage_) return;
        if (current == binaryPage_) {
            leftFileEdit_->setFocus(Qt::ShortcutFocusReason);
            leftFileEdit_->selectAll();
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
                   text("新建 CSV/TSV/HTML 表格比较会话；当前 HTML 只支持 UTF-8 单表。"));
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
    swapAction_->setShortcut(QKeySequence(text("Ctrl+Shift+S")));
    workflowux::bindCustomShortcut(jumpAction_, QStringLiteral("goToLine"),
                                   QKeySequence(text("Ctrl+G")));
    viewReportAction_->setShortcut(QKeySequence(text("Ctrl+Shift+P")));
    describeAction(viewReportAction_, QStringLiteral("viewReportAction"),
                   text("查看当前二进制比较报告。"));
    exportAction_->setShortcut(QKeySequence(text("Ctrl+Shift+E")));
    describeAction(exportAction_, QStringLiteral("binaryExportAction"),
                   text("导出范围：当前已保留的二进制差异及完整性状态"));
    workflowux::bindCustomShortcut(findAction_, QStringLiteral("find"),
                                   QKeySequence(text("Ctrl+F")));
    findNextAction_->setShortcut(QKeySequence(Qt::Key_F3));
    findPreviousAction_->setShortcut(QKeySequence(text("Shift+F3")));
    workflowux::bindCustomShortcut(replaceAction_, QStringLiteral("replace"),
                                   QKeySequence(text("Ctrl+H")));
    replaceAction_->setObjectName(text("replaceAction"));
    replaceAllAction_->setShortcut(QKeySequence(text("Ctrl+Shift+H")));
    replaceAllAction_->setObjectName(text("replaceAllAction"));
    toggleBookmarkAction_->setShortcut(QKeySequence(text("Ctrl+B")));
    previousBookmarkAction_->setShortcut(QKeySequence(text("Ctrl+Alt+Up")));
    nextBookmarkAction_->setShortcut(QKeySequence(text("Ctrl+Alt+Down")));
    differencesOnlyAction_->setShortcut(QKeySequence(text("Ctrl+D")));
    differencesOnlyAction_->setCheckable(true);
    differencesOnlyAction_->setEnabled(false);
    describeAction(differencesOnlyAction_, QStringLiteral("differencesOnlyAction"),
                   text("只显示当前保留的差异区域。"));
    saveLeftEditsAction_->setEnabled(false);
    saveRightEditsAction_->setEnabled(false);
    saveLeftEditsAction_->setObjectName(text("saveLeftEditsAction"));
    saveRightEditsAction_->setObjectName(text("saveRightEditsAction"));
    insertByteAction_->setShortcut(QKeySequence(Qt::Key_Insert));
    deleteByteAction_->setShortcut(QKeySequence(Qt::Key_Delete));
    undoEditAction_->setShortcut(QKeySequence::Undo);
    redoEditAction_->setShortcut(QKeySequence::Redo);
    for (QAction* hexAction : {insertByteAction_, deleteByteAction_, undoEditAction_, redoEditAction_}) {
        hexAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        leftHexEdit_->addAction(hexAction);
        rightHexEdit_->addAction(hexAction);
    }
    insertByteAction_->setObjectName(text("insertByteAction"));
    deleteByteAction_->setObjectName(text("deleteByteAction"));
    undoEditAction_->setObjectName(text("undoEditAction"));
    redoEditAction_->setObjectName(text("redoEditAction"));
    workflowux::bindCustomShortcut(startAction, QStringLiteral("recompare"), QKeySequence(Qt::Key_F5));
    workflowux::bindCustomShortcut(cancelAction, QStringLiteral("cancelTask"), QKeySequence(Qt::Key_Escape));
    workflowux::bindCustomShortcut(previousAction, QStringLiteral("prevDiff"), QKeySequence(Qt::Key_F7));
    workflowux::bindCustomShortcut(nextAction, QStringLiteral("nextDiff"), QKeySequence(Qt::Key_F8));
    allAction->setCheckable(true);
    allAction->setChecked(true);
    openLeftAction->setIcon(apptheme::icon(apptheme::IconId::Open));
    openRightAction->setIcon(apptheme::icon(apptheme::IconId::Open));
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
    startAction->setIcon(apptheme::icon(apptheme::IconId::Play));
    cancelAction->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    previousAction->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    nextAction->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    reloadAction->setIcon(apptheme::icon(apptheme::IconId::Reload));
    allAction->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    differencesOnlyAction_->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    rulesAction->setIcon(apptheme::icon(apptheme::IconId::Rules));
    formatAction->setIcon(apptheme::icon(apptheme::IconId::Format));
    swapAction_->setIcon(apptheme::icon(apptheme::IconId::Swap));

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
    sessionMenu->addAction(startAction);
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
    fileMenu->addSeparator();
    fileMenu->addAction(openLeftAction);
    fileMenu->addAction(openRightAction);
    fileMenu->addSeparator();
    fileMenu->addAction(exportAction_);
    fileMenu->addAction(saveLeftEditsAction_);
    fileMenu->addAction(saveRightEditsAction_);
    fileMenu->addSeparator();
    fileMenu->addAction(reloadAction);
    QMenu* editMenu = new QMenu(text("编辑(E)"), this);
    editMenu->addAction(undoEditAction_);
    editMenu->addAction(redoEditAction_);
    editMenu->addSeparator();
    editMenu->addAction(insertByteAction_);
    editMenu->addAction(deleteByteAction_);
    QMenu* searchMenu = new QMenu(text("搜索(R)"), this);
    searchMenu->addAction(nextAction);
    searchMenu->addAction(previousAction);
    searchMenu->addSeparator();
    searchMenu->addAction(findAction_);
    searchMenu->addAction(findNextAction_);
    searchMenu->addAction(findPreviousAction_);
    searchMenu->addAction(replaceAction_);
    searchMenu->addAction(replaceAllAction_);
    searchMenu->addSeparator();
    searchMenu->addAction(jumpAction_);
    searchMenu->addSeparator();
    searchMenu->addAction(toggleBookmarkAction_);
    searchMenu->addAction(previousBookmarkAction_);
    searchMenu->addAction(nextBookmarkAction_);
    searchMenu->addAction(clearBookmarksAction_);
    QMenu* viewMenu = new QMenu(text("视图(V)"), this);
    viewMenu->addAction(differencesOnlyAction_);
    viewMenu->addAction(viewReportAction_);
    QMenu* toolsMenu = new QMenu(text("工具(T)"), this);
    toolsMenu->addAction(swapAction_);
    toolsMenu->addSeparator();
    toolsMenu->addAction(settingsAction);
    QMenu* helpMenu = new QMenu(text("帮助(H)"), this);
    helpMenu->addAction(helpAction);
    helpMenu->addSeparator();
    helpMenu->addAction(aboutAction);
    defaultMenus_ = {sessionMenu, fileMenu, editMenu, searchMenu, viewMenu, toolsMenu, helpMenu};
    for (QMenu* menu : defaultMenus_) {
        classicMenuBar_->addMenu(menu);
    }
    const auto registerMenuShortcuts = [this](auto& self, QMenu* menu) -> void {
        if (!menu) return;
        for (QAction* act : menu->actions()) {
            if (!act) continue;
            if (QMenu* sub = act->menu()) {
                self(self, sub);
            } else if (!act->property("binaryOnlyAction").toBool()
                       && !act->shortcut().isEmpty()
                       && !actions().contains(act)) {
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

    sessionTabs_ = workflowux::createTitle(
        this, text("二进制比较"));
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

    QFrame* pathFrame = new QFrame(this);
    pathFrame->setObjectName(text("pathFrame"));
    pathFrame->setProperty("sessionSection", QStringLiteral("pathBar"));
    pathFrame->setFixedHeight(34);
    QHBoxLayout* pathLayout = new QHBoxLayout(pathFrame);
    pathLayout->setContentsMargins(4, 2, 4, 2);
    pathLayout->setSpacing(8);

    QFrame* leftPathPane = new QFrame(this);
    leftPathPane->setObjectName(text("leftPathPane"));
    leftPathPane->setProperty(
        "binaryInputSide",
        static_cast<int>(bincompare::BinaryInputSide::Left));
    QHBoxLayout* leftPathLayout = new QHBoxLayout(leftPathPane);
    leftPathLayout->setContentsMargins(4, 0, 4, 0);
    QLabel* leftBadge = new QLabel(text("A"), this);
    leftBadge->setObjectName(text("sideBadge"));
    leftBadge->setBuddy(leftFileEdit_);
    leftFileEdit_->setObjectName(text("binaryLeftPath"));
    leftFileButton_->setObjectName(text("binaryLeftBrowse"));
    leftFileEdit_->setFixedHeight(24);
    workflowux::configurePathField(leftBadge, leftFileEdit_, leftFileButton_,
                                   text("左侧二进制文件路径"));
    leftPathLayout->addWidget(leftBadge);
    leftPathLayout->addWidget(leftFileEdit_, 1);
    leftPathLayout->addWidget(leftFileButton_);

    QFrame* rightPathPane = new QFrame(this);
    rightPathPane->setObjectName(text("rightPathPane"));
    rightPathPane->setProperty(
        "binaryInputSide",
        static_cast<int>(bincompare::BinaryInputSide::Right));
    QHBoxLayout* rightPathLayout = new QHBoxLayout(rightPathPane);
    rightPathLayout->setContentsMargins(4, 0, 4, 0);
    QLabel* rightBadge = new QLabel(text("B"), this);
    rightBadge->setObjectName(text("sideBadge"));
    rightBadge->setBuddy(rightFileEdit_);
    rightFileEdit_->setObjectName(text("binaryRightPath"));
    rightFileButton_->setObjectName(text("binaryRightBrowse"));
    rightFileEdit_->setFixedHeight(24);
    workflowux::configurePathField(rightBadge, rightFileEdit_, rightFileButton_,
                                   text("右侧二进制文件路径"));
    rightPathLayout->addWidget(rightBadge);
    rightPathLayout->addWidget(rightFileEdit_, 1);
    rightPathLayout->addWidget(rightFileButton_);
    pathLayout->addWidget(leftPathPane, 1);
    pathLayout->addWidget(rightPathPane, 1);

    QFrame* ruleFrame = new QFrame(this);
    ruleFrame->setObjectName(text("ruleFrame"));
    ruleFrame->setProperty("sessionSection", QStringLiteral("commandBar"));
    QVBoxLayout* ruleLayout = new QVBoxLayout(ruleFrame);
    ruleLayout->setContentsMargins(8, 3, 8, 3);
    ruleLayout->setSpacing(3);

    ResponsiveCommandBar* commandLayout = new ResponsiveCommandBar(
        QStringLiteral("binaryCommandBar"), this);
    const auto makeBarButton = [this](const QString& objectName,
                                      QAction* action,
                                      bool filterPill = false) {
        QToolButton* btn = new QToolButton(this);
        btn->setObjectName(objectName);
        btn->setDefaultAction(action);
        btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btn->setIconSize(QSize(15, 15));
        if (filterPill) {
            btn->setProperty("filterPill", true);
        }
        return btn;
    };
    QToolButton* allBtn = makeBarButton(QStringLiteral("binaryAllButton"), allAction, true);
    QToolButton* diffsBtn = makeBarButton(QStringLiteral("binaryDiffsButton"), differencesOnlyAction_, true);
    QToolButton* nextBtn = makeBarButton(QStringLiteral("binaryNextButton"), nextAction);
    QToolButton* prevBtn = makeBarButton(QStringLiteral("binaryPrevButton"), previousAction);
    QToolButton* rulesBtn = makeBarButton(QStringLiteral("binaryRulesButton"), rulesAction);
    QToolButton* formatBtn = makeBarButton(QStringLiteral("binaryFormatButton"), formatAction);
    QToolButton* swapBtn = makeBarButton(QStringLiteral("binarySwapButton"), swapAction_);
    QToolButton* reloadBtn = makeBarButton(QStringLiteral("binaryReloadButton"), reloadAction);
    QToolButton* parameterToggle = new QToolButton(this);
    parameterToggle->setObjectName(text("parameterToggle"));
    parameterToggle->setText(text("参数"));
    parameterToggle->setProperty("sectionToggle", true);
    parameterToggle->setCheckable(true);
    parameterToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    parameterToggle->setArrowType(Qt::RightArrow);
    QLabel* parameterSummary = new QLabel(
        text("全文件 · 16 字节/行 · 64 MB · 自动显示差异"), this);
    parameterSummary->setObjectName(text("parameterSummary"));
    parameterSummary->setMinimumWidth(0);
    parameterSummary->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    parameterSummary->setToolTip(parameterSummary->text());
    commandLayout->addButton(allBtn, ResponsiveCommandBar::Essential, text("全部"));
    commandLayout->addButton(diffsBtn, ResponsiveCommandBar::Essential, text("仅差异"));
    commandLayout->addButton(nextBtn, ResponsiveCommandBar::Essential, text("下一处"));
    commandLayout->addButton(prevBtn, ResponsiveCommandBar::Essential, text("上一处"));
    commandLayout->addButton(rulesBtn, ResponsiveCommandBar::Secondary, text("规则"));
    commandLayout->addButton(formatBtn, ResponsiveCommandBar::Secondary, text("格式"));
    commandLayout->addButton(parameterToggle, ResponsiveCommandBar::Essential, text("参数"));
    commandLayout->addButton(swapBtn, ResponsiveCommandBar::Secondary, text("互换"));
    commandLayout->addButton(reloadBtn, ResponsiveCommandBar::Essential, text("重新比较"));
    commandLayout->addAuxiliaryWidget(parameterSummary, ResponsiveCommandBar::WideOnly);
    startButton_->hide();
    cancelButton_->hide();
    ruleLayout->addWidget(commandLayout);

    QFrame* parameterFrame = new QFrame(this);
    parameterFrame->setObjectName(text("parameterFrame"));
    parameterFrame->setProperty("sessionSection", QStringLiteral("advancedArea"));
    QHBoxLayout* parameterLayout = new QHBoxLayout(parameterFrame);
    parameterLayout->setContentsMargins(0, 2, 0, 1);
    parameterLayout->setSpacing(6);
    parameterLayout->addWidget(new QLabel(text("A 起始"), this));
    parameterLayout->addWidget(leftStartEdit_);
    parameterLayout->addWidget(new QLabel(text("B 起始"), this));
    parameterLayout->addWidget(rightStartEdit_);
    parameterLayout->addWidget(new QLabel(text("长度"), this));
    parameterLayout->addWidget(compareLengthEdit_);
    parameterLayout->addWidget(new QLabel(text("行宽"), this));
    parameterLayout->addWidget(lineBytesEdit_);
    parameterLayout->addWidget(new QLabel(text("块 MB"), this));
    parameterLayout->addWidget(blockSizeEdit_);
    parameterLayout->addWidget(new QLabel(text("差异上限"), this));
    parameterLayout->addWidget(maxDiffEdit_);
    parameterLayout->addWidget(showAllDiffCheck_);
    parameterLayout->addWidget(stopAtMaxCheck_);
    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    QVBoxLayout* sessionAdvancedLayout = new QVBoxLayout(sessionAdvancedRow);
    sessionAdvancedLayout->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedLayout->setSpacing(0);
    sessionAdvancedLayout->addWidget(parameterFrame);
    ruleLayout->addWidget(sessionAdvancedRow);
    parameterFrame->hide();
    sessionAdvancedRow->hide();
    connect(parameterToggle, &QToolButton::toggled,
            this, [parameterToggle, parameterFrame, sessionAdvancedRow](bool expanded) {
        parameterToggle->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        parameterFrame->setVisible(expanded);
        sessionAdvancedRow->setVisible(expanded);
    });
    connect(rulesAction, &QAction::triggered, this, [this, parameterToggle]() {
        parameterToggle->setChecked(true);
        leftStartEdit_->setFocus();
        leftStartEdit_->selectAll();
        statusLabel_->setText(text("Binary 规则仅包括起始偏移、比较长度、读取块和差异保留策略；当前不提供内容转换或完整文件格式表达式。"));
    });
    connect(formatAction, &QAction::triggered, this,
            [parameterToggle, this]() {
        parameterToggle->setChecked(true);
        lineBytesEdit_->setFocus();
        lineBytesEdit_->selectAll();
        statusLabel_->setText(text("Binary 格式仅控制每行显示 1–256 字节；改变行宽不会修改文件内容、比较范围或差异语义。"));
    });
    connect(allAction, &QAction::triggered, this, [this]() {
        differencesOnlyAction_->setChecked(false);
    });
    connect(differencesOnlyAction_, &QAction::toggled,
            allAction, [allAction](bool differencesOnly) {
        allAction->setChecked(!differencesOnly);
    });
    const auto updateParameterSummary = [this, parameterSummary]() {
        const QString range = compareLengthEdit_->text().trimmed() == QLatin1String("0")
            ? text("全文件")
            : text("长度 ") + compareLengthEdit_->text().trimmed();
        const QString limit = showAllDiffCheck_->isChecked()
            ? text("保留全部差异")
            : (stopAtMaxCheck_->isChecked()
                   ? text("快速扫描，保留前 ") + maxDiffEdit_->text().trimmed()
                   : text("自动显示差异"));
        const QString summary = range
            + text(" · ") + lineBytesEdit_->text().trimmed()
            + text(" 字节/行 · ") + blockSizeEdit_->text().trimmed()
            + text(" MB · ") + limit;
        parameterSummary->setText(summary);
        parameterSummary->setToolTip(summary);
    };
    connect(compareLengthEdit_, &QLineEdit::textChanged, this, updateParameterSummary);
    connect(lineBytesEdit_, &QLineEdit::textChanged, this, updateParameterSummary);
    connect(blockSizeEdit_, &QLineEdit::textChanged, this, updateParameterSummary);
    connect(maxDiffEdit_, &QLineEdit::textChanged, this, updateParameterSummary);
    connect(showAllDiffCheck_, &QCheckBox::toggled, this, updateParameterSummary);
    connect(stopAtMaxCheck_, &QCheckBox::toggled, this, updateParameterSummary);

    leftHexEdit_->setObjectName(text("leftHexView"));
    rightHexEdit_->setObjectName(text("rightHexView"));
    leftHexEdit_->setProperty(
        "binaryInputSide",
        static_cast<int>(bincompare::BinaryInputSide::Left));
    rightHexEdit_->setProperty(
        "binaryInputSide",
        static_cast<int>(bincompare::BinaryInputSide::Right));
    statusLabel_->setObjectName(text("binaryStatusLabel"));
    leftHexEdit_->setAccessibleName(text("左侧二进制十六进制结果"));
    rightHexEdit_->setAccessibleName(text("右侧二进制十六进制结果"));
    diffOverview_->setObjectName(text("binaryDifferenceOverview"));

    leftPaneInfoLabel_->setObjectName(text("paneInfoLabel"));
    rightPaneInfoLabel_->setObjectName(text("paneInfoLabel"));
    leftPaneInfoLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    rightPaneInfoLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    leftPaneInfoLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    rightPaneInfoLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    setBinaryInfo();

    QFrame* legendFrame = new QFrame(this);
    legendFrame->setObjectName(text("legendFrame"));
    legendFrame->setMaximumHeight(22);
    QHBoxLayout* legendLayout = new QHBoxLayout(legendFrame);
    legendLayout->setContentsMargins(8, 1, 8, 1);
    legendLayout->setSpacing(10);
    legendLayout->addWidget(new QLabel(text("<span style='color:#6f7780;'>■</span> 相同"), this));
    legendLayout->addWidget(new QLabel(text("<span style='color:#e25757;'>■</span> 差异"), this));
    legendLayout->addWidget(new QLabel(text("<span style='color:#f2b84b;'>■</span> 当前差异"), this));
    legendLayout->addWidget(new QLabel(text("<span style='color:#7d5bd6;'>◆</span> 书签"), this));
    legendLayout->addStretch(1);
    QLabel* viewModeLabel = new QLabel(text("显示：全部差异"), this);
    viewModeLabel->setObjectName(text("viewModeLabel"));
    legendLayout->addWidget(viewModeLabel);

    QWidget* leftPane = new QWidget(this);
    leftPane->setObjectName(QStringLiteral("binaryLeftContentPane"));
    QVBoxLayout* leftLayout = new QVBoxLayout(leftPane);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftHexStack_ = new QStackedWidget(leftPane);
    leftHexStack_->addWidget(leftHexEdit_);
    leftLayout->addWidget(leftPaneInfoLabel_);
    leftLayout->addWidget(leftHexStack_, 1);

    QWidget* rightPane = new QWidget(this);
    rightPane->setObjectName(QStringLiteral("binaryRightContentPane"));
    QVBoxLayout* rightLayout = new QVBoxLayout(rightPane);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightHexStack_ = new QStackedWidget(rightPane);
    rightHexStack_->addWidget(rightHexEdit_);
    rightLayout->addWidget(rightPaneInfoLabel_);
    rightLayout->addWidget(rightHexStack_, 1);
    defaultLeftHexEdit_ = leftHexEdit_;
    defaultRightHexEdit_ = rightHexEdit_;

    QSplitter* hexSplitter = new QSplitter(Qt::Horizontal, this);
    hexSplitter->setObjectName(text("comparisonSplitter"));
    hexSplitter->addWidget(leftPane);
    hexSplitter->addWidget(rightPane);
    hexSplitter->setStretchFactor(0, 1);
    hexSplitter->setStretchFactor(1, 1);

    QSplitter* mainSplitter = new QSplitter(Qt::Horizontal, this);
    mainSplitter->setObjectName(text("binaryMainSplitter"));
    mainSplitter->setProperty("sessionSection", QStringLiteral("content"));
    diffOverview_->setFixedWidth(30);
    mainSplitter->addWidget(diffOverview_);
    mainSplitter->addWidget(hexSplitter);
    mainSplitter->setStretchFactor(0, 0);
    mainSplitter->setStretchFactor(1, 1);
    mainSplitter->setCollapsible(0, false);
    mainSplitter->setCollapsible(1, false);
    mainSplitter->setSizes(QList<int>() << 30 << 1200);

    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(mainSplitter, 1);

    hexInspectorBar_ = new QFrame(sessionContent);
    hexInspectorBar_->setObjectName(QStringLiteral("hexDataInspector"));
    hexInspectorBar_->setFixedHeight(26);
    QHBoxLayout* inspLayout = new QHBoxLayout(hexInspectorBar_);
    inspLayout->setContentsMargins(8, 2, 8, 2);
    inspLayout->setSpacing(8);
    QLabel* inspTitle = new QLabel(text("数据解析"), hexInspectorBar_);
    inspTitle->setStyleSheet(QStringLiteral("font-weight: 600;"));
    hexInspectorEndianBtn_ = new QToolButton(hexInspectorBar_);
    hexInspectorEndianBtn_->setObjectName(QStringLiteral("hexInspectorEndianButton"));
    hexInspectorEndianBtn_->setText(QStringLiteral("LE"));
    hexInspectorEndianBtn_->setToolTip(text("切换小端 (LE) / 大端 (BE) 字节序"));
    hexInspectorEndianBtn_->setAutoRaise(true);
    connect(hexInspectorEndianBtn_, &QToolButton::clicked, this, [this]() {
        hexInspectorBigEndian_ = !hexInspectorBigEndian_;
        hexInspectorEndianBtn_->setText(hexInspectorBigEndian_ ? QStringLiteral("BE") : QStringLiteral("LE"));
        updateHexDataInspector(lastInspectedHex_);
    });
    hexInspectorLabel_ = new QLabel(text("点击任意字节查看 Int8/16/32/64、Float/Double 与 UTF-8 解析值"), hexInspectorBar_);
    hexInspectorLabel_->setObjectName(QStringLiteral("hexInspectorValues"));
    hexInspectorLabel_->setFont(apptheme::monoFont(8));
    hexInspectorLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    hexInspectorLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    inspLayout->addWidget(inspTitle);
    inspLayout->addWidget(hexInspectorEndianBtn_);
    inspLayout->addWidget(hexInspectorLabel_, 1);
    sessionContentLayout->addWidget(hexInspectorBar_);

    auto* sessionHeader = new workflowux::CompareShellHeader(ruleFrame, pathFrame, this);

    sessionHeader->addExtension(legendFrame);
    binaryPage_ = new workflowux::CompareShell(sessionHeader, sessionContent, binaryStatus, this);
    binaryPage_->setObjectName(text("binaryWorkflowPage"));
    startAction->setParent(binaryPage_);
    cancelAction->setParent(binaryPage_);
    previousAction->setParent(binaryPage_);
    nextAction->setParent(binaryPage_);
    swapAction_->setParent(binaryPage_);
    swapAction_->setObjectName(QStringLiteral("binarySwapAction"));
    allAction->setParent(binaryPage_);
    differencesOnlyAction_->setParent(binaryPage_);
    const auto attachBinaryShortcuts = [this](auto& self, QMenu* menu) -> void {
        if (!menu || !binaryPage_) return;
        for (QAction* act : menu->actions()) {
            if (!act) continue;
            if (QMenu* sub = act->menu()) {
                self(self, sub);
            } else if (act->property("binaryOnlyAction").toBool()
                       && !act->shortcut().isEmpty()
                       && !binaryPage_->actions().contains(act)) {
                act->setShortcutContext(Qt::WidgetWithChildrenShortcut);
                binaryPage_->addAction(act);
            }
        }
    };
    for (QMenu* menu : defaultMenus_) {
        attachBinaryShortcuts(attachBinaryShortcuts, menu);
    }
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
    workflowStack_->addWidget(binaryPage_);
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

    progressBar_->setMinimumWidth(160);
    progressBar_->setMaximumWidth(240);
    cancelButton_->setFixedHeight(22);
    binaryStatus->addProgressAction(cancelButton_);
    // Each comparison page owns its single 26px ShellStatus row.
    // The window statusBar stays collapsed unless transient Home messages need it.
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

    connect(leftFileButton_, &QPushButton::clicked, this, &CompareWindow::browseLeftFile);
    connect(rightFileButton_, &QPushButton::clicked, this, &CompareWindow::browseRightFile);
    const auto discardLoadedBookmarks = [this](const QString&) {
        if (restoreBookmarks_) {
            restoreBookmarks_ = false;
            bookmarks_.clear();
            diffOverview_->clearBookmarks();
            setRunning(false);
        }
    };
    connect(leftFileEdit_, &QLineEdit::textEdited, this, discardLoadedBookmarks);
    connect(rightFileEdit_, &QLineEdit::textEdited, this, discardLoadedBookmarks);
    connect(leftFileEdit_, &QLineEdit::textChanged,
            this, &CompareWindow::setBinaryInfo);
    connect(rightFileEdit_, &QLineEdit::textChanged,
            this, &CompareWindow::setBinaryInfo);
    connect(lineBytesEdit_, &QLineEdit::textChanged,
            this, &CompareWindow::setBinaryInfo);
    const auto persistAutoSession = [this]() {
        saveAutoSession();
    };
    connect(leftFileEdit_, &QLineEdit::editingFinished, this, persistAutoSession);
    connect(rightFileEdit_, &QLineEdit::editingFinished, this, persistAutoSession);
    connect(leftFileEdit_, &QLineEdit::returnPressed, this, [this]() {
        const QFileInfo info(leftFileEdit_->text().trimmed());
        if (info.exists() && info.isFile()) {
            refreshBinary(true);
        }
    });
    connect(rightFileEdit_, &QLineEdit::returnPressed, this, [this]() {
        const QFileInfo info(rightFileEdit_->text().trimmed());
        if (info.exists() && info.isFile()) {
            refreshBinary(true);
        }
    });
    connect(leftStartEdit_, &QLineEdit::editingFinished, this, persistAutoSession);
    connect(rightStartEdit_, &QLineEdit::editingFinished, this, persistAutoSession);
    connect(compareLengthEdit_, &QLineEdit::editingFinished, this, persistAutoSession);
    connect(lineBytesEdit_, &QLineEdit::editingFinished, this, persistAutoSession);
    connect(blockSizeEdit_, &QLineEdit::editingFinished, this, persistAutoSession);
    connect(maxDiffEdit_, &QLineEdit::editingFinished, this, persistAutoSession);
    connect(showAllDiffCheck_, &QCheckBox::toggled, this, persistAutoSession);
    connect(stopAtMaxCheck_, &QCheckBox::toggled, this, persistAutoSession);
    connect(startButton_, &QPushButton::clicked, startAction, &QAction::trigger);
    connect(cancelButton_, &QPushButton::clicked, cancelAction, &QAction::trigger);
    connect(openLeftAction, &QAction::triggered, this, &CompareWindow::browseLeftFile);
    connect(openRightAction, &QAction::triggered, this, &CompareWindow::browseRightFile);
    connect(saveSessionAction_, &QAction::triggered, this, &CompareWindow::saveSession);
    connect(saveSessionAsAction_, &QAction::triggered,
            this, &CompareWindow::saveSessionAs);
    connect(loadSessionAction_, &QAction::triggered, this, &CompareWindow::loadSession);
    connect(lockSessionAction_, &QAction::triggered,
            this, &CompareWindow::lockSession);
    connect(saveWorkspaceAction_, &QAction::triggered,
            this, &CompareWindow::saveWorkspaceAs);
    connect(loadWorkspaceAction_, &QAction::triggered,
            this, &CompareWindow::loadWorkspace);
    connect(folderCompareAction_, &QAction::triggered, this, &CompareWindow::showFolderCompare);
    connect(textCompareAction_, &QAction::triggered, this, &CompareWindow::showTextCompare);
    connect(clipboardCompareAction_, &QAction::triggered,
            this, &CompareWindow::showClipboardCompare);
    connect(textMergeAction_, &QAction::triggered, this, &CompareWindow::showTextMerge);
    connect(binaryCompareAction_, &QAction::triggered,
            this, [this]() { openSession(QStringLiteral("binary")); });
    connect(folderMergeAction_, &QAction::triggered, this, &CompareWindow::showFolderMerge);
    connect(imageCompareAction_, &QAction::triggered, this, &CompareWindow::showImageCompare);
    connect(archiveCompareAction_, &QAction::triggered,
            this, &CompareWindow::showArchiveCompare);
    connect(tableCompareAction_, &QAction::triggered,
            this, &CompareWindow::showTableCompare);
    connect(executableCompareAction_, &QAction::triggered,
            this, &CompareWindow::showExecutableCompare);
    connect(mediaCompareAction_, &QAction::triggered,
            this, &CompareWindow::showMediaCompare);
    connect(registryCompareAction_, &QAction::triggered,
            this, &CompareWindow::showRegistryCompare);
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
    connect(startAction, &QAction::triggered, this, &CompareWindow::startCompare);
    connect(viewRecompareAction_, &QAction::triggered, this, [this]() {
        dispatchViewAction(QStringLiteral("recompare"));
    });
    connect(cancelAction, &QAction::triggered, this, &CompareWindow::cancelCompare);
    connect(reloadAction, &QAction::triggered, this, &CompareWindow::startCompare);
    connect(swapAction_, &QAction::triggered, this, &CompareWindow::swapSides);
    connect(jumpAction_, &QAction::triggered, this, &CompareWindow::jumpToOffset);
    connect(exportAction_, &QAction::triggered, this, &CompareWindow::exportReport);
    connect(viewReportAction_, &QAction::triggered, this, &CompareWindow::showReport);
    connect(findAction_, &QAction::triggered, this, &CompareWindow::findBytes);
    connect(findNextAction_, &QAction::triggered, this, &CompareWindow::findNext);
    connect(findPreviousAction_, &QAction::triggered, this, &CompareWindow::findPrevious);
    connect(replaceAction_, &QAction::triggered, this, &CompareWindow::replaceSearchResult);
    connect(replaceAllAction_, &QAction::triggered,
            this, &CompareWindow::replaceSearch);
    connect(toggleBookmarkAction_, &QAction::triggered, this, &CompareWindow::toggleBookmark);
    connect(previousBookmarkAction_, &QAction::triggered, this, &CompareWindow::previousBookmark);
    connect(nextBookmarkAction_, &QAction::triggered, this, &CompareWindow::nextBookmark);
    connect(clearBookmarksAction_, &QAction::triggered, this, &CompareWindow::clearBookmarks);
    connect(differencesOnlyAction_, &QAction::toggled,
            this, [this, viewModeLabel](bool checked) {
        leftHexEdit_->setDifferencesOnly(checked);
        rightHexEdit_->setDifferencesOnly(checked);
        viewModeLabel->setText(checked ? text("显示：仅差异") : text("显示：全部内容"));
        diffOverview_->setViewport(leftHexEdit_->firstOffset(),
                                   leftHexEdit_->visibleByteCount());
    });
    connect(saveLeftEditsAction_, &QAction::triggered, this, &CompareWindow::saveLeftEdits);
    connect(saveRightEditsAction_, &QAction::triggered, this, &CompareWindow::saveRightEdits);
    connect(insertByteAction_, &QAction::triggered, this, &CompareWindow::insertSelectedByte);
    connect(deleteByteAction_, &QAction::triggered, this, &CompareWindow::deleteSelectedByte);
    connect(undoEditAction_, &QAction::triggered, this, &CompareWindow::undoActiveEdit);
    connect(redoEditAction_, &QAction::triggered, this, &CompareWindow::redoActiveEdit);
    binaryRecompareTimer_->setSingleShot(true);
    binaryRecompareTimer_->setInterval(kBinaryRecompareMs);
    connect(binaryRecompareTimer_, &QTimer::timeout,
            this, &CompareWindow::startRecompare);
    wireHexViewPair(leftHexEdit_, rightHexEdit_);
    connect(showAllDiffCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        maxDiffEdit_->setEnabled(!checked && !compareThread_);
        stopAtMaxCheck_->setEnabled(!checked && !compareThread_);
    });
    connect(nextAction, &QAction::triggered, this, [this]() {
        const int index = diffOverview_->selectedIndex() + 1;
        if (index >= 0 && index < diffOverview_->differenceCount()) {
            showDifference(index);
        }
    });
    connect(previousAction, &QAction::triggered, this, [this]() {
        const int index = diffOverview_->selectedIndex() - 1;
        if (index >= 0 && index < diffOverview_->differenceCount()) {
            showDifference(index);
        }
    });
    connect(diffOverview_, &DiffOverviewWidget::differenceActivated,
            this, &CompareWindow::showDifference);
    connect(diffOverview_, &DiffOverviewWidget::logicalOffsetActivated,
            this, [this](quint64 logicalOffset) {
        synchronizingScroll_ = true;
        leftHexEdit_->setFirstOffset(logicalOffset);
        rightHexEdit_->setFirstOffset(mapAtoB(logicalOffset));
        synchronizingScroll_ = false;
        diffOverview_->setViewport(leftHexEdit_->firstOffset(),
                                   leftHexEdit_->visibleByteCount());
        currentLogicalOffset_ = leftHexEdit_->firstOffset();
        hasCurrentLogicalOffset_ = true;
    });

    workflowux::setTabSequence({leftFileEdit_, leftFileButton_, rightFileEdit_,
                                rightFileButton_, parameterToggle,
                                leftHexEdit_, rightHexEdit_});
    if (titleBar_) {
        titleBar_->setDark(apptheme::isDark());
    }
    syncMenus();
    showWorkbench();
    setRunning(false);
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
    binaryRecompareTimer_->stop();
    disconnect(leftHexEdit_, 0, this, 0);
    disconnect(rightHexEdit_, 0, this, 0);
    if (compareThread_) {
        compareThread_->requestCancel();
        compareThread_->wait();
    }
    delete binaryRecompareTempDir_;
    binaryRecompareTempDir_ = 0;
    if (searchThread_) {
        searchThread_->requestCancel();
        searchThread_->wait();
    }
    if (replaceThread_) {
        replaceThread_->requestCancel();
        replaceThread_->wait();
    }
    if (workbenchPage_) {
        workflowStack_->removeWidget(workbenchPage_);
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
    bool hasTextEdits = false;
    for (const OpenSession& session : sessions_) {
        const bool tDirty = textDirty(session);
        if (tDirty) {
            hasTextEdits = true;
        }
        if (session.dirty || tDirty) {
            ++dirtyCount;
        }
    }
    const bool hasBinaryEdits = leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits();
    if (hasBinaryEdits || hasTextEdits) {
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
                }
            }
            if (leftHexEdit_->hasEdits()) {
                saveLeftEdits();
                if (leftHexEdit_->hasEdits()) allSaved = false;
            }
            if (rightHexEdit_->hasEdits()) {
                saveRightEdits();
                if (rightHexEdit_->hasEdits()) allSaved = false;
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
    bool binaryCancelRequested = false;
    for (const OpenSession& session : sessions_) {
        if (!taskRunning(session) || !session.page) {
            continue;
        }
        if (session.workflowId == QLatin1String("text")) {
            static_cast<TextCompareDialog*>(session.page)->requestCancel();
            continue;
        }
        if (auto* folder = qobject_cast<FolderCompareDialog*>(session.page)) {
            folder->cancelCompare();
            continue;
        }
        if (auto* table = qobject_cast<TableCompareDialog*>(session.page)) {
            table->cancelCompare();
            continue;
        }
        if (auto* image = qobject_cast<ImageCompareDialog*>(session.page)) {
            image->cancelCompare();
            continue;
        }
        if (auto* archive = qobject_cast<ArchiveCompareDialog*>(session.page)) {
            archive->cancelCompare();
            continue;
        }
        if (auto* executable = qobject_cast<ExecutableCompareDialog*>(session.page)) {
            executable->cancelCompare();
            continue;
        }
        if (auto* media = qobject_cast<MediaCompareDialog*>(session.page)) {
            media->cancelCompare();
            continue;
        }
        if (auto* registry = qobject_cast<RegistryCompareDialog*>(session.page)) {
            registry->cancelCompare();
            continue;
        }
        if (auto* textMerge = qobject_cast<TextMergeDialog*>(session.page)) {
            textMerge->cancelMerge();
            continue;
        }
        if (auto* folderMerge = qobject_cast<FolderMergeDialog*>(session.page)) {
            folderMerge->cancelTask();
            continue;
        }
        if (session.page == binaryPage_) {
            if (!binaryCancelRequested) {
                cancelCompare();
                binaryCancelRequested = true;
            }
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

bool CompareWindow::currentBinarySession(bincompare::CompareSession* session) const
{
    if (!session) {
        return false;
    }

    bincompare::CompareOptions options;
    QString error;
    if (!buildCompareOptions(&options, &error)) {
        return false;
    }

    const QString leftPath = leftFileEdit_->text().trimmed();
    const QString rightPath = rightFileEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        return false;
    }

    quint64 maxDifferences = 0;
    if (!parseU64(maxDiffEdit_, text("最大差异段"), &maxDifferences, &error)
        || maxDifferences == 0) {
        return false;
    }

    bincompare::CompareSession current;
    current.leftPath = leftPath;
    current.rightPath = rightPath;
    current.startOffsetA = options.startOffsetA;
    current.startOffsetB = options.startOffsetB;
    current.compareLength = options.compareLength;
    current.lineBytes = lineBytesEdit_->text().trimmed().toInt();
    current.blockSizeMb = blockSizeEdit_->text().trimmed().toInt();
    current.maxDifferences = maxDifferences;
    current.showAllDifferences = showAllDiffCheck_->isChecked();
    current.stopAtMaxDifferences = stopAtMaxCheck_->isChecked();
    current.bookmarks = bookmarks_;
    *session = current;
    return true;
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
    if (compareThread_ || searchThread_ || replaceThread_
        || leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits()) {
        QMessageBox::warning(this,
                             text("无法载入会话"),
                             text("请先结束当前二进制任务并保存或放弃字节修改。"));
        return false;
    }
    leftFileEdit_->setText(session.leftPath);
    rightFileEdit_->setText(session.rightPath);
    leftStartEdit_->setText(QString::number(session.startOffsetA));
    rightStartEdit_->setText(QString::number(session.startOffsetB));
    compareLengthEdit_->setText(QString::number(session.compareLength));
    lineBytesEdit_->setText(QString::number(session.lineBytes));
    blockSizeEdit_->setText(QString::number(session.blockSizeMb));
    maxDiffEdit_->setText(QString::number(session.maxDifferences));
    showAllDiffCheck_->setChecked(session.showAllDifferences);
    stopAtMaxCheck_->setChecked(session.stopAtMaxDifferences);

    differences_.clear();
    diffOverview_->clearDifferences();
    bookmarks_ = session.bookmarks;
    diffOverview_->setBookmarks(bookmarks_);
    restoreBookmarks_ = true;
    lastLeftPath_.clear();
    lastRightPath_.clear();
    lastReportStatus_ = binaryreport::Running;
    searchPattern_.clear();
    searchMask_.clear();
    searchPath_.clear();
    searchDescription_.clear();
    hasSearchResult_ = false;
    hasCurrentLogicalOffset_ = false;
    leftHexEdit_->clearView();
    rightHexEdit_->clearView();
    differencesOnlyAction_->setChecked(false);
    differencesOnlyAction_->setEnabled(false);
    showBinaryWorkspace();
    statusLabel_->setText(statusText);
    setRunning(false);
    saveAutoSession();
    return true;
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
    if (compareThread_ || searchThread_ || replaceThread_) {
        QMessageBox::warning(this,
                             text("任务正在运行"),
                             text("请等待当前比对或搜索任务结束。"));
        return;
    }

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
    if (compareThread_ || searchThread_ || replaceThread_) {
        QMessageBox::warning(this,
                             text("任务正在运行"),
                             text("请等待当前比对或搜索任务结束。"));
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
    const int currentIndex = activeSessionIndex();
    if (currentIndex >= 0 && sessions_.at(currentIndex).page == binaryPage_
        && (taskRunning(sessions_.at(currentIndex))
            || leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits())) {
        QMessageBox::warning(this,
                             text("无法切换到主页"),
                             text("请先结束当前二进制任务并保存或放弃字节修改。"));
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
    showBinaryMenu(false);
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

    const int currentIndex = activeSessionIndex();
    if (currentIndex >= 0
        && sessions_.at(currentIndex).workflowId == QLatin1String("binary")
        && (taskRunning(sessions_.at(currentIndex))
            || leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits())) {
        QMessageBox::warning(this,
                             text("无法新建会话"),
                             text("请先结束当前二进制任务并保存或放弃字节修改。"));
        return;
    }

    QWidget* page = workflowId == QLatin1String("binary")
        ? binaryPage_
        : createWorkflowPage(workflowId);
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
    const bool sharedBinaryPage = page == binaryPage_;
    const auto targetSessionId = [this, sessionId, sharedBinaryPage]() {
        return sharedBinaryPage ? activeSessionId_ : sessionId;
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

    if (page == binaryPage_) {
        const QList<QLineEdit*> edits = {
            leftFileEdit_, rightFileEdit_, leftStartEdit_, rightStartEdit_,
            compareLengthEdit_, lineBytesEdit_, blockSizeEdit_, maxDiffEdit_
        };
        for (QLineEdit* edit : edits) {
            if (edit) {
                connect(edit, &QLineEdit::textChanged, this,
                        [this, targetSessionId](const QString&) {
                    setSessionDirty(targetSessionId());
                });
            }
        }
        for (QCheckBox* box : {showAllDiffCheck_, stopAtMaxCheck_}) {
            if (box) {
                connect(box, &QCheckBox::toggled, this,
                        [this, targetSessionId](bool) {
                    setSessionDirty(targetSessionId());
                });
            }
        }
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
    if (session.page == binaryPage_ && session.sessionId != activeSessionId_) {
        return;
    }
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
    const bool dirty = session.dirty || textDirty(session);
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
    if (session.page == binaryPage_) {
        return compareThread_ || searchThread_ || replaceThread_;
    }
    if (session.workflowId == QLatin1String("text") && session.page) {
        return static_cast<const TextCompareDialog*>(session.page)->isComparisonRunning();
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

bool CompareWindow::textDirty(const OpenSession& session) const
{
    if (!session.page) {
        return false;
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

void CompareWindow::wireHexViewPair(HexViewWidget* left, HexViewWidget* right)
{
    if (!left || !right) return;
    left->setProperty("binaryInputSide", static_cast<int>(bincompare::BinaryInputSide::Left));
    right->setProperty("binaryInputSide", static_cast<int>(bincompare::BinaryInputSide::Right));
    left->setAccessibleName(text("左侧二进制十六进制结果"));
    right->setAccessibleName(text("右侧二进制十六进制结果"));
    auto zoomPair = [left, right](int delta) {
        int nextSize = apptheme::monoFontSize();
        if (delta != 0) {
            const int cur = left->font().pointSize() > 0 ? left->font().pointSize() : apptheme::monoFontSize();
            nextSize = qBound(8, cur + delta, 24);
        }
        QFont lf = left->font();
        lf.setPointSize(nextSize);
        left->setFont(lf);
        QFont rf = right->font();
        rf.setPointSize(nextSize);
        right->setFont(rf);
    };
    connect(left, &HexViewWidget::fontZoomRequested, this, zoomPair);
    connect(right, &HexViewWidget::fontZoomRequested, this, zoomPair);
    connect(left, &HexViewWidget::contentsEdited, this, [this, left]() {
        if (left == leftHexEdit_) {
            binaryContentEdited();
            updateHexDataInspector(left);
        }
    });
    connect(right, &HexViewWidget::contentsEdited, this, [this, right]() {
        if (right == rightHexEdit_) {
            binaryContentEdited();
            updateHexDataInspector(right);
        }
    });
    connect(left, &HexViewWidget::editStateChanged, this, [this, left](bool modified) {
        if (left != leftHexEdit_) return;
        saveLeftEditsAction_->setEnabled(modified && !compareThread_);
        undoEditAction_->setEnabled(!compareThread_
                                    && (leftHexEdit_->canUndoEdit() || rightHexEdit_->canUndoEdit()));
        redoEditAction_->setEnabled(!compareThread_
                                    && (leftHexEdit_->canRedoEdit() || rightHexEdit_->canRedoEdit()));
    });
    connect(right, &HexViewWidget::editStateChanged, this, [this, right](bool modified) {
        if (right != rightHexEdit_) return;
        saveRightEditsAction_->setEnabled(modified && !compareThread_);
        undoEditAction_->setEnabled(!compareThread_
                                    && (leftHexEdit_->canUndoEdit() || rightHexEdit_->canUndoEdit()));
        redoEditAction_->setEnabled(!compareThread_
                                    && (leftHexEdit_->canRedoEdit() || rightHexEdit_->canRedoEdit()));
    });
    connect(left, &HexViewWidget::firstOffsetChanged, this, [this, left](quint64 logicalOffset) {
        if (left != leftHexEdit_ || synchronizingScroll_) return;
        synchronizingScroll_ = true;
        rightHexEdit_->setFirstOffset(mapAtoB(logicalOffset));
        synchronizingScroll_ = false;
        diffOverview_->setViewport(logicalOffset, leftHexEdit_->visibleByteCount());
        currentLogicalOffset_ = logicalOffset;
        hasCurrentLogicalOffset_ = true;
    });
    connect(right, &HexViewWidget::firstOffsetChanged, this, [this, right](quint64 logicalOffset) {
        if (right != rightHexEdit_ || synchronizingScroll_) return;
        const quint64 leftLogicalOffset = mapBtoA(logicalOffset);
        synchronizingScroll_ = true;
        leftHexEdit_->setFirstOffset(leftLogicalOffset);
        synchronizingScroll_ = false;
        diffOverview_->setViewport(leftLogicalOffset, rightHexEdit_->visibleByteCount());
        currentLogicalOffset_ = leftLogicalOffset;
        hasCurrentLogicalOffset_ = true;
    });
    connect(left, &HexViewWidget::selectionChanged, this, [this, left](quint64, quint64) {
        if (left == leftHexEdit_) updateHexDataInspector(left);
    });
    connect(right, &HexViewWidget::selectionChanged, this, [this, right](quint64, quint64) {
        if (right == rightHexEdit_) updateHexDataInspector(right);
    });
}

void CompareWindow::updateHexDataInspector(HexViewWidget* source)
{
    if (!hexInspectorLabel_) return;
    HexViewWidget* view = source ? source : lastInspectedHex_;
    if (view != leftHexEdit_ && view != rightHexEdit_) {
        view = leftHexEdit_;
    }
    lastInspectedHex_ = view;
    if (!view || !view->hasSelection()) {
        hexInspectorLabel_->setText(text("点击任意字节查看 Int8/16/32/64、Float/Double 与 UTF-8 解析值"));
        return;
    }
    const quint64 pos = view->selectionStart();
    const quint64 selLen = view->selectionLength();
    const QByteArray raw = view->readBytesAt(pos, 8);
    if (raw.isEmpty()) {
        hexInspectorLabel_->setText(text("当前位置无可读字节"));
        return;
    }
    const auto readU16 = [&](const uchar* p) -> quint16 {
        return hexInspectorBigEndian_
            ? static_cast<quint16>((quint16(p[0]) << 8) | p[1])
            : static_cast<quint16>((quint16(p[1]) << 8) | p[0]);
    };
    const auto readU32 = [&](const uchar* p) -> quint32 {
        return hexInspectorBigEndian_
            ? ((quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | p[3])
            : ((quint32(p[3]) << 24) | (quint32(p[2]) << 16) | (quint32(p[1]) << 8) | p[0]);
    };
    const auto readU64 = [&](const uchar* p) -> quint64 {
        quint64 v = 0;
        if (hexInspectorBigEndian_) {
            for (int i = 0; i < 8; ++i) v = (v << 8) | p[i];
        } else {
            for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
        }
        return v;
    };
    const uchar* p = reinterpret_cast<const uchar*>(raw.constData());
    const qint8 i8 = static_cast<qint8>(p[0]);
    const quint8 u8 = p[0];
    QStringList parts;
    parts << QStringLiteral("%1 0x%2%3")
                 .arg(view == rightHexEdit_ ? QStringLiteral("B") : QStringLiteral("A"),
                      view->offsetText(pos),
                      selLen > 1 ? text(" [%1B]").arg(selLen) : QString());
    parts << QStringLiteral("i8:%1 u8:%2").arg(i8).arg(u8);
    if (raw.size() >= 2) {
        const quint16 u16 = readU16(p);
        parts << QStringLiteral("i16:%1 u16:%2").arg(static_cast<qint16>(u16)).arg(u16);
    }
    if (raw.size() >= 4) {
        const quint32 u32 = readU32(p);
        float f32 = 0.0f;
        std::memcpy(&f32, &u32, sizeof(float));
        parts << QStringLiteral("i32:%1 u32:%2 f32:%3")
                     .arg(static_cast<qint32>(u32)).arg(u32).arg(f32, 0, 'g', 5);
    }
    if (raw.size() >= 8) {
        const quint64 u64 = readU64(p);
        double f64 = 0.0;
        std::memcpy(&f64, &u64, sizeof(double));
        parts << QStringLiteral("i64:%1 f64:%2")
                     .arg(static_cast<qint64>(u64)).arg(f64, 0, 'g', 6);
    }
    QString ascii;
    for (int i = 0; i < qMin(raw.size(), 4); ++i) {
        const uchar c = p[i];
        ascii.append((c >= 32 && c <= 126) ? QChar(c) : QLatin1Char('.'));
    }
    parts << QStringLiteral("ASCII:\"%1\"").arg(ascii);
    hexInspectorLabel_->setText(parts.join(QStringLiteral(" | ")));
}

void CompareWindow::saveBinaryTabContext(const QString& sessionId)
{
    if (sessionId.isEmpty() || !leftHexEdit_ || !rightHexEdit_) return;
    BinaryTabContext& ctx = binaryTabs_[sessionId];
    ctx.leftHex = leftHexEdit_;
    ctx.rightHex = rightHexEdit_;
    ctx.differences = differences_;
    ctx.lastLeftPath = lastLeftPath_;
    ctx.lastRightPath = lastRightPath_;
    ctx.statusText = statusLabel_->text();
    ctx.lastReportStatus = lastReportStatus_;
    ctx.currentLogicalOffset = currentLogicalOffset_;
    ctx.lastTotalBytes = lastTotalBytes_;
    ctx.hasCurrentLogicalOffset = hasCurrentLogicalOffset_;
    ctx.differencesOnly = differencesOnlyAction_->isChecked();
    ctx.lastMaxDifferencesReached = lastMaxDifferencesReached_;
    ctx.bookmarks = bookmarks_;
}

void CompareWindow::switchBinaryTabContext(const OpenSession& session)
{
    if (!activeBinId_.isEmpty() && activeBinId_ != session.sessionId) {
        saveBinaryTabContext(activeBinId_);
    }
    if (binaryTabs_.contains(session.sessionId)) {
        const BinaryTabContext& ctx = binaryTabs_[session.sessionId];
        restoringSessionState_ = true;
        QString error;
        applyWorkflowState(QStringLiteral("binary"), binaryPage_, session.state, &error);
        restoringSessionState_ = false;
        if (leftHexEdit_ && leftHexEdit_ != ctx.leftHex) {
            leftHexEdit_->setObjectName(QString());
        }
        if (rightHexEdit_ && rightHexEdit_ != ctx.rightHex) {
            rightHexEdit_->setObjectName(QString());
        }
        leftHexEdit_ = ctx.leftHex;
        rightHexEdit_ = ctx.rightHex;
        leftHexEdit_->setObjectName(text("leftHexView"));
        rightHexEdit_->setObjectName(text("rightHexView"));
        leftHexStack_->setCurrentWidget(leftHexEdit_);
        rightHexStack_->setCurrentWidget(rightHexEdit_);
        differences_ = ctx.differences;
        lastLeftPath_ = ctx.lastLeftPath;
        lastRightPath_ = ctx.lastRightPath;
        lastReportStatus_ = ctx.lastReportStatus;
        currentLogicalOffset_ = ctx.currentLogicalOffset;
        lastTotalBytes_ = ctx.lastTotalBytes;
        hasCurrentLogicalOffset_ = ctx.hasCurrentLogicalOffset;
        lastMaxDifferencesReached_ = ctx.lastMaxDifferencesReached;
        bookmarks_ = ctx.bookmarks;
        diffOverview_->setDifferences(differences_, lastOptions_, lastTotalBytes_);
        diffOverview_->setBookmarks(bookmarks_);
        diffOverview_->setViewport(leftHexEdit_->firstOffset(), leftHexEdit_->visibleByteCount());
        differencesOnlyAction_->setChecked(ctx.differencesOnly);
        differencesOnlyAction_->setEnabled(!differences_.isEmpty());
        saveLeftEditsAction_->setEnabled(leftHexEdit_->hasEdits() && !compareThread_);
        saveRightEditsAction_->setEnabled(rightHexEdit_->hasEdits() && !compareThread_);
        undoEditAction_->setEnabled(!compareThread_
                                    && (leftHexEdit_->canUndoEdit() || rightHexEdit_->canUndoEdit()));
        redoEditAction_->setEnabled(!compareThread_
                                    && (leftHexEdit_->canRedoEdit() || rightHexEdit_->canRedoEdit()));
        statusLabel_->setText(ctx.statusText);
        setBinaryInfo();
        updateHexDataInspector(leftHexEdit_);
        setRunning(false);
        return;
    }

    // Allocate dedicated HexViewWidget pair for this new binary tab (reuse default pair if unused)
    bool defaultInUse = false;
    for (auto it = binaryTabs_.constBegin(); it != binaryTabs_.constEnd(); ++it) {
        if (it.value().leftHex == defaultLeftHexEdit_) {
            defaultInUse = true;
            break;
        }
    }
    HexViewWidget* newLeft = nullptr;
    HexViewWidget* newRight = nullptr;
    if (!defaultInUse && defaultLeftHexEdit_ && defaultRightHexEdit_) {
        newLeft = defaultLeftHexEdit_;
        newRight = defaultRightHexEdit_;
    } else {
        newLeft = new HexViewWidget(leftHexStack_);
        newRight = new HexViewWidget(rightHexStack_);
        leftHexStack_->addWidget(newLeft);
        rightHexStack_->addWidget(newRight);
        wireHexViewPair(newLeft, newRight);
    }
    if (leftHexEdit_ && leftHexEdit_ != newLeft) leftHexEdit_->setObjectName(QString());
    if (rightHexEdit_ && rightHexEdit_ != newRight) rightHexEdit_->setObjectName(QString());
    leftHexEdit_ = newLeft;
    rightHexEdit_ = newRight;
    leftHexEdit_->setObjectName(text("leftHexView"));
    rightHexEdit_->setObjectName(text("rightHexView"));
    leftHexStack_->setCurrentWidget(leftHexEdit_);
    rightHexStack_->setCurrentWidget(rightHexEdit_);
    resetBinary(session);
    saveBinaryTabContext(session.sessionId);
    updateHexDataInspector(leftHexEdit_);
}

void CompareWindow::destroyBinaryTabContext(const QString& sessionId)
{
    if (!binaryTabs_.contains(sessionId)) return;
    BinaryTabContext ctx = binaryTabs_.take(sessionId);
    if (ctx.leftHex && ctx.leftHex != defaultLeftHexEdit_) {
        if (leftHexEdit_ == ctx.leftHex) {
            leftHexEdit_ = defaultLeftHexEdit_;
            leftHexEdit_->setObjectName(text("leftHexView"));
            leftHexStack_->setCurrentWidget(leftHexEdit_);
        }
        leftHexStack_->removeWidget(ctx.leftHex);
        ctx.leftHex->deleteLater();
    } else if (ctx.leftHex) {
        ctx.leftHex->clearView();
    }
    if (ctx.rightHex && ctx.rightHex != defaultRightHexEdit_) {
        if (rightHexEdit_ == ctx.rightHex) {
            rightHexEdit_ = defaultRightHexEdit_;
            rightHexEdit_->setObjectName(text("rightHexView"));
            rightHexStack_->setCurrentWidget(rightHexEdit_);
        }
        rightHexStack_->removeWidget(ctx.rightHex);
        ctx.rightHex->deleteLater();
    } else if (ctx.rightHex) {
        ctx.rightHex->clearView();
    }
}

void CompareWindow::resetBinary(const OpenSession& session)
{
    restoringSessionState_ = true;
    QString error;
    applyWorkflowState(QStringLiteral("binary"), binaryPage_, session.state, &error);
    restoringSessionState_ = false;
    if (!error.isEmpty()) {
        statusLabel_->setText(text("无法恢复二进制会话：") + error);
        return;
    }

    differences_.clear();
    diffOverview_->clearDifferences();
    diffOverview_->setBookmarks(bookmarks_);
    restoreBookmarks_ = true;
    lastLeftPath_.clear();
    lastRightPath_.clear();
    lastReportStatus_ = binaryreport::Running;
    searchPattern_.clear();
    searchMask_.clear();
    searchPath_.clear();
    searchDescription_.clear();
    hasSearchResult_ = false;
    hasCurrentLogicalOffset_ = false;
    leftHexEdit_->clearView();
    rightHexEdit_->clearView();
    differencesOnlyAction_->setChecked(false);
    differencesOnlyAction_->setEnabled(false);
    statusLabel_->setText(text("已切换二进制会话配置；请重新开始比较。"));
    setRunning(false);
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
    if (previousIndex >= 0 && sessions_.at(previousIndex).page == binaryPage_
        && taskRunning(sessions_.at(previousIndex))) {
        synchronizingSessionTabs_ = true;
        sessionTabs_->setCurrentIndex(previousIndex);
        synchronizingSessionTabs_ = false;
        showStatus(
            text("请先等待当前二进制比较或搜索任务结束，再切换会话。"), 10000);
        return false;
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
    if (session.page == binaryPage_) {
        if (activeBinId_ != session.sessionId) {
            switchBinaryTabContext(session);
            activeBinId_ = session.sessionId;
        }
    }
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
    const bool hasBinaryEdits = session.page == binaryPage_
        && session.sessionId == activeSessionId_
        && (leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits());
    const bool hasTextEdits = textDirty(session);
    if (hasBinaryEdits || hasTextEdits) {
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
            } else if (hasBinaryEdits) {
                if (leftHexEdit_->hasEdits()) {
                    saveLeftEdits();
                    if (leftHexEdit_->hasEdits()) saved = false;
                }
                if (rightHexEdit_->hasEdits()) {
                    saveRightEdits();
                    if (rightHexEdit_->hasEdits()) saved = false;
                }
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
    if (session.sessionId == activeBinId_) {
        activeBinId_.clear();
        binaryRecompareTimer_->stop();
    }
    destroyBinaryTabContext(session.sessionId);
    sessions_.removeAt(index);
    synchronizingSessionTabs_ = true;
    sessionTabs_->removeTab(index);
    synchronizingSessionTabs_ = false;
    detachChildren(session.sessionId);
    if (session.page != binaryPage_) {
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
        if (session.page != binaryPage_) {
            workflowStack_->removeWidget(session.page);
            delete session.page;
        }
    }
    sessions_.clear();
    activeSessionId_.clear();
    activeBinId_.clear();
    const QStringList allBinIds = binaryTabs_.keys();
    for (const QString& bid : allBinIds) {
        destroyBinaryTabContext(bid);
    }
    binaryRecompareTimer_->stop();
    synchronizingSessionTabs_ = true;
    while (sessionTabs_->count() > 0) {
        sessionTabs_->removeTab(sessionTabs_->count() - 1);
    }
    synchronizingSessionTabs_ = false;
    differences_.clear();
    bookmarks_.clear();
    diffOverview_->clearDifferences();
    diffOverview_->clearBookmarks();
    leftHexEdit_->clearView();
    rightHexEdit_->clearView();
    restoreBookmarks_ = false;
    setRunning(false);
    syncMenus();
}

QWidget* CompareWindow::createWorkflowPage(const QString& workflowId)
{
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
        TextCompareDialog* page = new TextCompareDialog(leftFileEdit_->text().trimmed(),
                                                        rightFileEdit_->text().trimmed(),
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
        return new TextMergeDialog(QString(),
                                   leftFileEdit_->text().trimmed(),
                                   rightFileEdit_->text().trimmed(),
                                   workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("foldermerge")) {
        auto* page = new FolderMergeDialog(QString(),
                                           leftFileEdit_->text().trimmed(),
                                           rightFileEdit_->text().trimmed(),
                                           workflowStack_, appMenus_);
        connect(page, &FolderMergeDialog::openTextMergeRequested, this,
                [this](const QString& basePath, const QString& leftPath,
                       const QString& rightPath, const QString& outputPath) {
                    Q_UNUSED(outputPath);
                    openSession(QStringLiteral("merge"));
                    QWidget* cur = workflowStack_ ? workflowStack_->currentWidget() : nullptr;
                    if (auto* tm = qobject_cast<TextMergeDialog*>(cur)) {
                        if (!basePath.isEmpty()) tm->setInputPath(0, basePath);
                        if (!leftPath.isEmpty()) tm->setInputPath(1, leftPath);
                        if (!rightPath.isEmpty()) tm->setInputPath(2, rightPath);
                    }
                });
        return page;
    }
    if (workflowId == QLatin1String("image")) {
        return new ImageCompareDialog(leftFileEdit_->text().trimmed(),
                                      rightFileEdit_->text().trimmed(),
                                      workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("archive")) {
        ArchiveCompareDialog* page = new ArchiveCompareDialog(leftFileEdit_->text().trimmed(),
                                                              rightFileEdit_->text().trimmed(),
                                                              workflowStack_, appMenus_);
        connect(page, &ArchiveCompareDialog::openFilesRequested,
                this, &CompareWindow::openArchiveFiles);
        return page;
    }
    if (workflowId == QLatin1String("table")) {
        return new TableCompareDialog(leftFileEdit_->text().trimmed(),
                                      rightFileEdit_->text().trimmed(),
                                      workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("executable")) {
        return new ExecutableCompareDialog(leftFileEdit_->text().trimmed(),
                                           rightFileEdit_->text().trimmed(),
                                           workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("media")) {
        return new MediaCompareDialog(leftFileEdit_->text().trimmed(),
                                      rightFileEdit_->text().trimmed(),
                                      workflowStack_, appMenus_);
    }
    if (workflowId == QLatin1String("registry")) {
        return new RegistryCompareDialog(leftFileEdit_->text().trimmed(),
                                         rightFileEdit_->text().trimmed(),
                                         workflowStack_, appMenus_);
    }
    return 0;
}

void CompareWindow::showBinaryMenu(bool visible)
{
    const QList<QAction*> actions = findChildren<QAction*>();
    for (QAction* action : actions) {
        if (action->property("binaryOnlyAction").toBool()) {
            action->setVisible(visible);
        }
    }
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
    if (current && current != workbenchPage_ && current != binaryPage_) {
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
    if (current == binaryPage_) {
        return statusLabel_;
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
    showBinaryMenu(page == binaryPage_);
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
    leftFileEdit_->setFocus();
}

bool CompareWindow::openStartupArguments(const QStringList& arguments)
{
    if (arguments.isEmpty()) {
        return openStartup();
    }
    if (compareThread_ || searchThread_ || replaceThread_) {
        const QString busyMessage = text("当前任务正在运行，无法处理新的启动参数。");
        statusLabel_->setText(busyMessage);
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
            statusLabel_->setText(invalidArg);
            showStatus(invalidArg);
            return false;
        }

        QString error;
        if (!loadSessionFile(path, &error)) {
            const QString loadError = text("无法从启动参数载入会话：") + error;
            statusLabel_->setText(loadError);
            showStatus(loadError);
            return false;
        }
        showStatus(text("已从启动参数载入会话：") + path, 10000);
        return true;
    }

    if (arguments.size() != 2) {
        const QString invalidCount = text("启动参数只支持一个 .bfcworkspace、一个 .bfcsession，或两个本地文件/文件夹。");
        statusLabel_->setText(invalidCount);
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
        statusLabel_->setText(
            text("已打开新的二进制比较页，请选择左右文件后按 F5 开始比较；需要会话主页可点击左上角“主页”。"));
        setRunning(false);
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
        statusLabel_->setText(msg);
        showStatus(msg);
        return false;
    }

    const QString leftPath = QDir::toNativeSeparators(paths.at(0));
    const QString rightPath = QDir::toNativeSeparators(paths.at(1));
    const QFileInfo leftInfo(leftPath);
    const QFileInfo rightInfo(rightPath);
    if (!leftInfo.exists() || !rightInfo.exists()) {
        const QString msg = sourceName + text("路径不存在，请重新选择两个本地项目。");
        statusLabel_->setText(msg);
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
    statusLabel_->setText(mismatch);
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
    const bool hasBinaryEdits = session.page == binaryPage_
        && session.sessionId == activeSessionId_
        && (leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits());
    const bool hasTextEdits = textDirty(session);
    if (!hasBinaryEdits && !hasTextEdits) {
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
        } else if (hasBinaryEdits) {
            if (leftHexEdit_->hasEdits()) {
                saveLeftEdits();
                if (leftHexEdit_->hasEdits()) saved = false;
            }
            if (rightHexEdit_->hasEdits()) {
                saveRightEdits();
                if (rightHexEdit_->hasEdits()) saved = false;
            }
        }
        return saved;
    }
    if (chosen == QMessageBox::Yes && hasBinaryEdits) {
        binaryRecompareTimer_->stop();
        leftHexEdit_->clearView();
        rightHexEdit_->clearView();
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

    if (targetWf == QLatin1String("binary")
        && (compareThread_ || searchThread_ || replaceThread_)) {
        QMessageBox::warning(this, text("任务正在运行"),
                             text("请等待当前二进制比对或搜索任务结束。"));
        return false;
    }

    OpenSession& s = sessions_[index];
    if (s.workflowId != targetWf) {
        if (targetWf == QLatin1String("binary")
            && (leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits())) {
            QMessageBox::warning(this, text("无法切换文件"),
                                 text("另一个二进制会话存在未保存的字节修改，请先保存或放弃。"));
            return false;
        }
        QWidget* newPage = targetWf == QLatin1String("binary")
            ? binaryPage_
            : createWorkflowPage(targetWf);
        if (!newPage) {
            return false;
        }
        QWidget* oldPage = s.page;
        if (oldPage == binaryPage_) {
            if (activeBinId_ == s.sessionId) {
                activeBinId_.clear();
            }
        } else if (oldPage) {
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
        if (newPage == binaryPage_) {
            activeBinId_ = s.sessionId;
        }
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
        } else {
            leftFileEdit_->setText(leftPath);
            rightFileEdit_->setText(rightPath);
            leftStartEdit_->setText(text("0"));
            rightStartEdit_->setText(text("0"));
            compareLengthEdit_->setText(text("0"));
            differences_.clear();
            diffOverview_->clearDifferences();
            bookmarks_.clear();
            diffOverview_->clearBookmarks();
            restoreBookmarks_ = false;
            leftHexEdit_->setFiles(leftPath, rightPath, 0, 0, 0);
            rightHexEdit_->setFiles(rightPath, leftPath, 0, 0, 0);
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
    } else {
        leftFileEdit_->setText(leftPath);
        rightFileEdit_->setText(rightPath);
        leftStartEdit_->setText(text("0"));
        rightStartEdit_->setText(text("0"));
        compareLengthEdit_->setText(text("0"));
        bookmarks_.clear();
        diffOverview_->clearBookmarks();
        restoreBookmarks_ = false;
        refreshBinary(true);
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
                statusLabel_->setText(text("已从") + sourceName + text("打开单侧文本内容预览。"));
                return true;
            }
        }
        if (workflowId == QLatin1String("image")) {
            openSession(QStringLiteral("image"));
            if (auto* id = qobject_cast<ImageCompareDialog*>(workflowStack_->currentWidget())) {
                id->previewSingleSide(isRight, targetPath);
                finishChild();
                statusLabel_->setText(text("已从") + sourceName + text("打开单侧图像预览。"));
                return true;
            }
        }
        leftFileEdit_->setText(leftPath);
        rightFileEdit_->setText(rightPath);
        leftStartEdit_->setText(text("0"));
        rightStartEdit_->setText(text("0"));
        compareLengthEdit_->setText(text("0"));
        showBinaryWorkspace();
        leftHexEdit_->setFiles(leftPath, rightPath, 0, 0, 0);
        rightHexEdit_->setFiles(rightPath, leftPath, 0, 0, 0);
        finishChild();
        statusLabel_->setText(text("已从") + sourceName + text("打开单侧二进制预览。"));
        return true;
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
                statusLabel_->setText(text("已从") + sourceName
                                      + text("按类型自动打开两个文件并开始比较。"));
                return true;
            }
        }
    }

    leftFileEdit_->setText(leftPath);
    rightFileEdit_->setText(rightPath);
    leftStartEdit_->setText(text("0"));
    rightStartEdit_->setText(text("0"));
    compareLengthEdit_->setText(text("0"));
    bookmarks_.clear();
    diffOverview_->clearBookmarks();
    restoreBookmarks_ = false;
    showBinaryWorkspace();
    finishChild();
    statusLabel_->setText(text("已从") + sourceName
                          + text("载入两个文件，正在自动比较。"));
    refreshBinary(true);
    return true;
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
        statusLabel_->setText(msg);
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
    if (workflowPrefix == QLatin1String("binary")) {
        HexViewWidget* sideHex = rightSide ? rightHexEdit_ : leftHexEdit_;
        if (sideHex && sideHex->hasEdits()
            && QMessageBox::question(
                   this,
                   text("放弃未保存字节修改"),
                   text("当前%1文件包含未保存的字节修改，替换为新文件将丢失这些修改。是否继续？")
                       .arg(rightSide ? text("右侧") : text("左侧")),
                   QMessageBox::Yes | QMessageBox::No,
                   QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        QLineEdit* edit = rightSide ? rightFileEdit_ : leftFileEdit_;
        edit->setText(normalized);
        refreshBinary(true);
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
            statusLabel_->setText(text("当前页面无法接收文件夹拖放。"));
            return;
        }
        folderPage->dropFolders({normalized}, rightSide);
        return;
    }

    showBinaryWorkspace();
    (rightSide ? rightFileEdit_ : leftFileEdit_)->setText(normalized);
    refreshBinary(true);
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
    const auto showDropStatus = [this, textPage, folder, table, image, archive, executable, media, registry, textMerge, folderMerge](const QString& message) {
        if (textPage) {
            textPage->setDropStatus(message);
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
            statusLabel_->setText(message);
            showStatus(message);
        }
    };
    if (compareThread_ || searchThread_ || replaceThread_) {
        QMessageBox::warning(this,
                             text("任务正在运行"),
                             text("请等待当前比对或搜索任务结束。"));
        return;
    }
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
    const bincompare::BinaryInputSide binarySide =
        dropTargetSide(target, this);
    bool rightSide = binarySide == bincompare::BinaryInputSide::Right;
    bool hasSide = binarySide != bincompare::BinaryInputSide::Neutral;
    if (!hasSide) {
        QWidget* current = target;
        while (current && current != this) {
            const QString name = current->objectName();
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
            current = current->parentWidget();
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
        if (binarySide != bincompare::BinaryInputSide::Neutral) {
            const bincompare::BinaryDropRequest request = {
                paths,
                binarySide,
                false,
                !leftFileEdit_->text().trimmed().isEmpty(),
                !rightFileEdit_->text().trimmed().isEmpty()
            };
            const bincompare::BinaryDropDecision decision =
                bincompare::decideBinaryDrop(request);
            if (!decision.accepted) {
                showDropStatus(decision.error);
                return;
            }
            HexViewWidget* sideHex = rightSide ? rightHexEdit_ : leftHexEdit_;
            if (sideHex && sideHex->hasEdits()
                && QMessageBox::question(
                       this,
                       text("放弃未保存字节修改"),
                       text("当前%1文件包含未保存的字节修改，替换为新文件将丢失这些修改。是否继续？")
                           .arg(rightSide ? text("右侧") : text("左侧")),
                       QMessageBox::Yes | QMessageBox::No,
                       QMessageBox::No) != QMessageBox::Yes) {
                return;
            }
            QLineEdit* edit = rightSide ? rightFileEdit_ : leftFileEdit_;
            edit->setText(paths.constFirst());
            refreshBinary(true);
            return;
        }
        openDroppedPath(paths.constFirst(), hasSide && rightSide);
        return;
    }
    const QFileInfo first(paths.at(0));
    const QFileInfo second(paths.at(1));
    if (first.isDir() != second.isDir()) {
        showDropStatus(text("拖放的两个项目必须同为文件或同为文件夹。"));
        return;
    }

    if (binarySide != bincompare::BinaryInputSide::Neutral
        && first.isFile() && second.isFile()) {
        const bincompare::BinaryDropRequest request = {
            paths,
            binarySide,
            false,
            !leftFileEdit_->text().trimmed().isEmpty(),
            !rightFileEdit_->text().trimmed().isEmpty()
        };
        const bincompare::BinaryDropDecision decision =
            bincompare::decideBinaryDrop(request);
        if (!decision.accepted) {
            showDropStatus(decision.error);
            return;
        }
        if ((leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits())
            && QMessageBox::question(
                   this,
                   text("放弃未保存字节修改"),
                   text("当前二进制视图包含未保存的字节修改，替换为新文件将丢失这些修改。是否继续？"),
                   QMessageBox::Yes | QMessageBox::No,
                   QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        leftFileEdit_->setText(paths.at(0));
        rightFileEdit_->setText(paths.at(1));
        refreshBinary(decision.compareImmediately);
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
                statusLabel_->setText(text("当前比较页面无法自动开始比较。"));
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

void CompareWindow::refreshBinary(bool autoCompare)
{
    if (compareThread_ || searchThread_ || replaceThread_) {
        return;
    }

    const QString pathA = leftFileEdit_->text().trimmed();
    const QString pathB = rightFileEdit_->text().trimmed();
    const QFileInfo infoA(pathA);
    const QFileInfo infoB(pathB);
    const bool validA = infoA.exists() && infoA.isFile();
    const bool validB = infoB.exists() && infoB.isFile();

    binaryResultStale_ = true;
    lastReportStatus_ = binaryreport::Running;
    lastLeftPath_.clear();
    lastRightPath_.clear();
    lastTotalBytes_ = 0;
    lastBytesCompared_ = 0;
    lastElapsedMs_ = 0;
    differences_.clear();
    diffOverview_->clearDifferences();
    differencesOnlyAction_->setChecked(false);
    differencesOnlyAction_->setEnabled(false);
    progressBar_->setValue(0);
    updateLabels(0, 0, 0);

    const quint64 startA = leftStartEdit_->text().trimmed().toULongLong();
    const quint64 startB = rightStartEdit_->text().trimmed().toULongLong();
    const quint64 compareLength = compareLengthEdit_->text().trimmed().toULongLong();
    const int lineBytes = lineBytesEdit_->text().trimmed().toInt();
    if (validA) {
        leftHexEdit_->setFiles(pathA, validB ? pathB : QString(),
                               startA, startB, compareLength);
    } else {
        leftHexEdit_->clearView();
    }
    if (validB) {
        rightHexEdit_->setFiles(pathB, validA ? pathA : QString(),
                                startB, startA, compareLength);
    } else {
        rightHexEdit_->clearView();
    }
    leftHexEdit_->setLineBytes(lineBytes > 0 ? lineBytes : 16);
    rightHexEdit_->setLineBytes(lineBytes > 0 ? lineBytes : 16);
    diffOverview_->setViewport(0, (std::max)(leftHexEdit_->visibleByteCount(),
                                             rightHexEdit_->visibleByteCount()));

    if (validA && validB && autoCompare) {
        startCompare();
        return;
    }

    if (validA && validB) {
        statusLabel_->setText(text("左右文件已载入，等待比较。"));
    } else if (validA) {
        statusLabel_->setText(text("已载入左侧文件，等待右侧文件。"));
    } else if (validB) {
        statusLabel_->setText(text("已载入右侧文件，等待左侧文件。"));
    } else {
        statusLabel_->setText(text("请选择左右两个二进制文件"));
    }
    saveAutoSession();
}

void CompareWindow::browseLeftFile()
{
    if (leftHexEdit_->hasEdits()
        && QMessageBox::question(
               this,
               text("放弃未保存字节修改"),
               text("当前左侧文件包含未保存的字节修改，更换文件将丢失这些修改。是否继续？"),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, text("选择左侧文件 A"));
    if (!path.isEmpty()) {
        leftFileEdit_->setText(path);
        refreshBinary(true);
    }
}

void CompareWindow::browseRightFile()
{
    if (rightHexEdit_->hasEdits()
        && QMessageBox::question(
               this,
               text("放弃未保存字节修改"),
               text("当前右侧文件包含未保存的字节修改，更换文件将丢失这些修改。是否继续？"),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, text("选择右侧文件 B"));
    if (!path.isEmpty()) {
        rightFileEdit_->setText(path);
        refreshBinary(true);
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
    const int currentIndex = activeSessionIndex();
    if (currentIndex >= 0
        && sessions_.at(currentIndex).page == binaryPage_
        && (leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits())) {
        if (error) {
            *error = text("请先保存或放弃当前二进制字节修改，再载入会话。");
        }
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

    QWidget* page = entry.workflowId == QLatin1String("binary")
        ? binaryPage_ : createWorkflowPage(entry.workflowId);
    if (!page) {
        if (error) *error = text("无法创建会话页面：") + entry.workflowId;
        return false;
    }
    if (page != binaryPage_
        && !applyWorkflowState(entry.workflowId, page, entry.state, error)) {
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

    if (workflowId == QLatin1String("binary")) {
        if (leftFileEdit_) state.insert(QStringLiteral("binaryLeftPath"), leftFileEdit_->text());
        if (rightFileEdit_) state.insert(QStringLiteral("binaryRightPath"), rightFileEdit_->text());
        if (leftStartEdit_) state.insert(QStringLiteral("binaryStartOffsetA"), leftStartEdit_->text());
        if (rightStartEdit_) state.insert(QStringLiteral("binaryStartOffsetB"), rightStartEdit_->text());
        if (compareLengthEdit_) state.insert(QStringLiteral("binaryCompareLength"), compareLengthEdit_->text());
        if (lineBytesEdit_) state.insert(QStringLiteral("binaryLineBytes"), lineBytesEdit_->text());
        if (blockSizeEdit_) state.insert(QStringLiteral("binaryBlockSizeMb"), blockSizeEdit_->text());
        if (maxDiffEdit_) state.insert(QStringLiteral("maxDifferences"), maxDiffEdit_->text());
        if (showAllDiffCheck_) state.insert(QStringLiteral("showAllDifferences"), showAllDiffCheck_->isChecked());
        if (stopAtMaxCheck_) state.insert(QStringLiteral("stopAtMaxDifferences"), stopAtMaxCheck_->isChecked());
        QJsonArray bookmarks;
        for (quint64 bookmark : bookmarks_) {
            bookmarks.append(QString::number(bookmark));
        }
        state.insert(QStringLiteral("binaryBookmarks"), bookmarks);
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
        if (session.page != binaryPage_ || session.sessionId == activeSessionId_) {
            session.state = workflowState(session.workflowId, session.page);
        }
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

    if (workflowId == QLatin1String("binary")) {
        if (!leftFileEdit_ || !rightFileEdit_ || !leftStartEdit_ || !rightStartEdit_
            || !compareLengthEdit_ || !lineBytesEdit_ || !blockSizeEdit_ || !maxDiffEdit_
            || !showAllDiffCheck_ || !stopAtMaxCheck_) {
            if (error) *error = text("二进制比较页面控件尚未初始化。");
            return false;
        }
        leftFileEdit_->setText(state.value(QStringLiteral("binaryLeftPath")).toString());
        rightFileEdit_->setText(state.value(QStringLiteral("binaryRightPath")).toString());
        leftStartEdit_->setText(state.value(QStringLiteral("binaryStartOffsetA")).toString());
        rightStartEdit_->setText(state.value(QStringLiteral("binaryStartOffsetB")).toString());
        compareLengthEdit_->setText(state.value(QStringLiteral("binaryCompareLength")).toString());
        lineBytesEdit_->setText(state.value(QStringLiteral("binaryLineBytes")).toString());
        blockSizeEdit_->setText(state.value(QStringLiteral("binaryBlockSizeMb")).toString());
        maxDiffEdit_->setText(state.value(QStringLiteral("maxDifferences")).toString());
        showAllDiffCheck_->setChecked(state.value(QStringLiteral("showAllDifferences")).toBool());
        stopAtMaxCheck_->setChecked(state.value(QStringLiteral("stopAtMaxDifferences")).toBool());
        bookmarks_.clear();
        for (const QJsonValue& bookmark : state.value(
                 QStringLiteral("binaryBookmarks")).toArray()) {
            bookmarks_.append(bookmark.toString().toULongLong());
        }
        std::sort(bookmarks_.begin(), bookmarks_.end());
        bookmarks_.erase(std::unique(bookmarks_.begin(), bookmarks_.end()),
                         bookmarks_.end());
        return true;
    }
    if (error) *error = text("不支持恢复工作流：") + workflowId;
    return false;
}

bool CompareWindow::applyWorkspace(const bincompare::CompareWorkspace& workspace,
                                   QString* error)
{
    QVector<OpenSession> stagedSessions;
    for (const bincompare::WorkspaceEntry& entry : workspace.entries) {
        QWidget* page = entry.workflowId == QLatin1String("binary")
            ? binaryPage_
            : createWorkflowPage(entry.workflowId);
        if (!page) {
            if (error) *error = text("无法创建工作区页面：") + entry.workflowId;
            for (const OpenSession& staged : stagedSessions) {
                if (staged.page != binaryPage_) delete staged.page;
            }
            return false;
        }
        if (page != binaryPage_
            && !applyWorkflowState(entry.workflowId, page, entry.state, error)) {
            delete page;
            for (const OpenSession& staged : stagedSessions) {
                if (staged.page != binaryPage_) delete staged.page;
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
    for (const OpenSession& session : sessions_) {
        if (session.dirty || textDirty(session)) {
            ++dirtyCount;
        }
    }
    const bool hasBinaryEdits = leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits();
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
    if (compareThread_ || searchThread_ || replaceThread_) {
        QMessageBox::warning(this,
                             text("任务正在运行"),
                             text("请等待当前比对或搜索任务结束。"));
        return;
    }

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
    if (compareThread_ || searchThread_ || replaceThread_) {
        QMessageBox::warning(this,
                             text("任务正在运行"),
                             text("请等待当前比对或搜索任务结束。"));
        return;
    }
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
    if (compareThread_ || searchThread_ || replaceThread_) {
        QMessageBox::warning(this,
                             text("任务正在运行"),
                             text("请等待当前比对或搜索任务结束。"));
        return;
    }

    openRoutedFiles(leftPath, rightPath, text("压缩包比较"));
}

void CompareWindow::openTextOffsets(const QString& leftPath,
                                    const QString& rightPath,
                                    quint64 offsetA,
                                    quint64 offsetB)
{
    if (compareThread_ || searchThread_ || replaceThread_) {
        QMessageBox::warning(this,
                             text("任务正在运行"),
                             text("请等待当前比对或搜索任务结束。"));
        return;
    }

    showBinaryWorkspace();
    leftFileEdit_->setText(leftPath);
    rightFileEdit_->setText(rightPath);
    leftStartEdit_->setText(QString::number(offsetA));
    rightStartEdit_->setText(QString::number(offsetB));
    compareLengthEdit_->setText(text("0"));
    lastLeftPath_ = leftPath;
    lastRightPath_ = rightPath;
    lastOptions_ = bincompare::CompareOptions();
    lastOptions_.startOffsetA = offsetA;
    lastOptions_.startOffsetB = offsetB;
    differences_.clear();
    diffOverview_->clearDifferences();
    bookmarks_.clear();
    diffOverview_->clearBookmarks();
    restoreBookmarks_ = false;
    leftHexEdit_->setFiles(leftPath, rightPath, offsetA, offsetB, 0);
    rightHexEdit_->setFiles(rightPath, leftPath, offsetB, offsetA, 0);
    showOffset(0, false, false, 0, 0, 1);
    statusLabel_->setText(text("已从文本差异跳转到二进制偏移：A %1，B %2")
                              .arg(formatHexOffset(offsetA))
                              .arg(formatHexOffset(offsetB)));
    setRunning(false);
    saveAutoSession();
}

void CompareWindow::startCompare()
{
    if (compareThread_ || searchThread_ || replaceThread_) {
        QMessageBox::warning(this, text("任务正在运行"), text("请等待当前比对或搜索任务结束。"));
        return;
    }
    const bool dynamicRecomparePending = binaryRecompareTimer_->isActive();
    binaryRecompareTimer_->stop();
    const auto restoreDynamicRecompare = [this, dynamicRecomparePending]() {
        if (dynamicRecomparePending) {
            binaryRecompareTimer_->start();
        }
    };
    if ((leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits())
            && QMessageBox::question(this,
                                     text("放弃未保存修改"),
                                     text("重新比对会放弃尚未保存的字节修改，是否继续？"),
                                     QMessageBox::Yes | QMessageBox::No,
                                     QMessageBox::No) != QMessageBox::Yes) {
        restoreDynamicRecompare();
        return;
    }
    const QString pathA = leftFileEdit_->text().trimmed();
    const QString pathB = rightFileEdit_->text().trimmed();
    if (pathA.isEmpty() || pathB.isEmpty()) {
        QMessageBox::warning(this, text("缺少文件"), text("请先选择左侧文件 A 和右侧文件 B。"));
        restoreDynamicRecompare();
        return;
    }

    const QFileInfo infoA(pathA);
    const QFileInfo infoB(pathB);
    if (!infoA.exists() || !infoA.isFile()) {
        QMessageBox::warning(this, text("文件 A 无效"), text("左侧文件 A 不存在或不是普通文件。"));
        restoreDynamicRecompare();
        return;
    }
    if (!infoB.exists() || !infoB.isFile()) {
        QMessageBox::warning(this, text("文件 B 无效"), text("右侧文件 B 不存在或不是普通文件。"));
        restoreDynamicRecompare();
        return;
    }

    bincompare::CompareOptions options;
    QString error;
    if (!buildCompareOptions(&options, &error)) {
        QMessageBox::warning(this, text("参数无效"), error);
        restoreDynamicRecompare();
        return;
    }

    binaryRecompareTimer_->stop();
    delete binaryRecompareTempDir_;
    binaryRecompareTempDir_ = 0;
    binaryResultStale_ = false;
    binaryUsesEdits_ = false;

    lastOptions_ = options;
    lastLeftPath_ = pathA;
    lastRightPath_ = pathB;
    lastModifiedA_ = infoA.lastModified();
    lastModifiedB_ = infoB.lastModified();
    lastReportStatus_ = binaryreport::Running;
    lastSizeA_ = static_cast<quint64>(infoA.size());
    lastSizeB_ = static_cast<quint64>(infoB.size());
    lastTotalBytes_ = 0;
    lastBytesCompared_ = 0;
    lastElapsedMs_ = 0;
    lastProgressMs_ = -1;
    lastSizeDifferent_ = false;
    lastMaxDifferencesReached_ = false;
    lastReportError_.clear();
    searchPattern_.clear();
    searchMask_.clear();
    searchPath_.clear();
    searchDescription_.clear();
    hasSearchResult_ = false;
    differences_.clear();
    diffOverview_->clearDifferences();
    diffOverview_->clearBookmarks();
    differencesOnlyAction_->setChecked(false);
    differencesOnlyAction_->setEnabled(false);
    if (!restoreBookmarks_) {
        bookmarks_.clear();
    }
    restoreBookmarks_ = false;
    diffOverview_->setBookmarks(bookmarks_);
    hasCurrentLogicalOffset_ = false;
    leftHexEdit_->setFiles(pathA, pathB,
                           options.startOffsetA, options.startOffsetB,
                           options.compareLength);
    rightHexEdit_->setFiles(pathB, pathA,
                            options.startOffsetB, options.startOffsetA,
                            options.compareLength);
    leftHexEdit_->setLineBytes(lineBytesEdit_->text().toInt());
    rightHexEdit_->setLineBytes(lineBytesEdit_->text().toInt());
    diffOverview_->setViewport(0, leftHexEdit_->visibleByteCount());

    progressBar_->setValue(0);
    timer_.restart();
    updateLabels(0, 0, 0);
    progressBar_->setFormat(text("比较中 %p%"));
    progressBar_->setToolTip(progressBar_->format());
    statusLabel_->setText(text("正在比较文件，请勿关闭窗口"));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    saveAutoSession();

    launchCompareThread(pathA, pathB);
}

void CompareWindow::launchCompareThread(const QString& pathA, const QString& pathB)
{
    compareThread_ = new CompareThread(pathA, pathB, lastOptions_, this);
    connect(compareThread_, &CompareThread::progressUpdated,
            this, &CompareWindow::updateCompareProgress);
    connect(compareThread_, &CompareThread::compareCompleted,
            this, &CompareWindow::compareCompleted);
    connect(compareThread_, &CompareThread::compareCanceled,
            this, &CompareWindow::compareCanceled);
    connect(compareThread_, &CompareThread::compareFailed,
            this, &CompareWindow::compareFailed);

    CompareThread* runningThread = compareThread_;
    connect(runningThread, &QThread::finished, this, [this, runningThread]() {
        runningThread->deleteLater();
        if (compareThread_ == runningThread) {
            compareThread_ = 0;
            updateSessionTab(activeSessionIndex());
        }
        delete binaryRecompareTempDir_;
        binaryRecompareTempDir_ = 0;
    });

    setRunning(true);
    compareThread_->start();
}

void CompareWindow::invalidateEdit()
{
    binaryResultStale_ = true;
    binaryUsesEdits_ = false;
    lastReportStatus_ = binaryreport::Running;
    lastTotalBytes_ = 0;
    lastBytesCompared_ = 0;
    lastElapsedMs_ = 0;
    lastProgressMs_ = -1;
    lastSizeDifferent_ = false;
    lastMaxDifferencesReached_ = false;
    lastReportError_.clear();
    const quint64 leftOffset = leftHexEdit_->firstOffset();
    const quint64 rightOffset = rightHexEdit_->firstOffset();
    differences_.clear();
    diffOverview_->clearDifferences();
    differencesOnlyAction_->setChecked(false);
    updateHexDiffs();
    leftHexEdit_->setFirstOffset(leftOffset);
    rightHexEdit_->setFirstOffset(rightOffset);
    leftHexEdit_->setCurrentRange(0, 0);
    rightHexEdit_->setCurrentRange(0, 0);
    searchPattern_.clear();
    searchMask_.clear();
    searchPath_.clear();
    searchDescription_.clear();
    hasSearchResult_ = false;
    hasCurrentLogicalOffset_ = false;
    progressBar_->setValue(0);
    comparedLabel_->setText(text("-"));
    speedLabel_->setText(text("-"));
    diffCountLabel_->setText(text("0"));
    elapsedLabel_->setText(text("0 s"));
    setRunning(false);
}

void CompareWindow::binaryContentEdited()
{
    if ((compareThread_ && compareThread_->isRunning())
            || searchThread_ || replaceThread_) {
        return;
    }

    binaryRecompareTimer_->stop();
    invalidateEdit();

    if (leftFileEdit_->text().trimmed() != lastLeftPath_
            || rightFileEdit_->text().trimmed() != lastRightPath_) {
        statusLabel_->setText(text("字节已修改，旧差异已失效；文件路径也已改变，请先保存修改，再按 F5 使用当前路径重新比较。"));
        return;
    }

    const quint64 leftSize = leftHexEdit_->logicalFileSize();
    const quint64 rightSize = rightHexEdit_->logicalFileSize();
    if (leftSize > kBinaryRecompareLimit
            || rightSize > kBinaryRecompareLimit - leftSize) {
        statusLabel_->setText(text("字节已修改，旧差异已失效；左右未保存内容合计超过 4 MiB，不自动重比。请先保存修改，再按 F5 重新比较。"));
        return;
    }

    statusLabel_->setText(text("字节已修改，旧差异已失效；将在停止输入 350 ms 后动态重新比较未保存内容…"));
    binaryRecompareTimer_->start();
}

void CompareWindow::startRecompare()
{
    if (!binaryResultStale_ || compareThread_ || searchThread_ || replaceThread_) {
        return;
    }

    const QString pathA = leftFileEdit_->text().trimmed();
    const QString pathB = rightFileEdit_->text().trimmed();
    if (pathA != lastLeftPath_ || pathB != lastRightPath_
            || !QFileInfo(pathA).isFile() || !QFileInfo(pathB).isFile()) {
        statusLabel_->setText(text("无法动态重比：原始文件路径已改变或文件不可用。请先保存可保留的修改，再按 F5 重新比较。"));
        return;
    }

    const quint64 leftSize = leftHexEdit_->logicalFileSize();
    const quint64 rightSize = rightHexEdit_->logicalFileSize();
    if (leftSize > kBinaryRecompareLimit
            || rightSize > kBinaryRecompareLimit - leftSize) {
        statusLabel_->setText(text("左右未保存内容合计超过 4 MiB，无法动态重比。请先保存修改，再按 F5 重新比较。"));
        return;
    }

    bincompare::CompareOptions options;
    QString error;
    if (!buildCompareOptions(&options, &error)) {
        statusLabel_->setText(text("无法动态重比：") + error);
        return;
    }

    delete binaryRecompareTempDir_;
    binaryRecompareTempDir_ = new QTemporaryDir;
    if (!binaryRecompareTempDir_->isValid()) {
        const QString temporaryError = binaryRecompareTempDir_->errorString();
        delete binaryRecompareTempDir_;
        binaryRecompareTempDir_ = 0;
        statusLabel_->setText(text("无法创建动态重比临时目录：") + temporaryError);
        return;
    }

    const QString snapshotA = binaryRecompareTempDir_->filePath(QStringLiteral("left.bin"));
    const QString snapshotB = binaryRecompareTempDir_->filePath(QStringLiteral("right.bin"));
    if (!leftHexEdit_->writeSnapshot(snapshotA, &error)
            || !rightHexEdit_->writeSnapshot(snapshotB, &error)) {
        delete binaryRecompareTempDir_;
        binaryRecompareTempDir_ = 0;
        statusLabel_->setText(text("无法准备动态重比快照：") + error);
        return;
    }

    lastOptions_ = options;
    lastModifiedA_ = QFileInfo(pathA).lastModified();
    lastModifiedB_ = QFileInfo(pathB).lastModified();
    lastSizeA_ = leftSize;
    lastSizeB_ = rightSize;
    lastReportStatus_ = binaryreport::Running;
    lastTotalBytes_ = 0;
    lastBytesCompared_ = 0;
    lastElapsedMs_ = 0;
    lastProgressMs_ = -1;
    lastSizeDifferent_ = false;
    lastMaxDifferencesReached_ = false;
    lastReportError_.clear();
    binaryUsesEdits_ = leftHexEdit_->hasEdits()
        || rightHexEdit_->hasEdits();

    progressBar_->setValue(0);
    timer_.restart();
    updateLabels(0, 0, 0);
    statusLabel_->setText(binaryUsesEdits_
                              ? text("正在动态重新比较当前未保存的二进制内容…")
                              : text("正在动态恢复原文件的二进制比较结果…"));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    launchCompareThread(snapshotA, snapshotB);
}

void CompareWindow::cancelCompare()
{
    if (compareThread_) {
        compareThread_->requestCancel();
    } else if (searchThread_) {
        searchThread_->requestCancel();
    } else if (replaceThread_) {
        replaceThread_->requestCancel();
    } else {
        return;
    }

    binaryCancelAction_->setEnabled(false);
    const QString cancelText = replaceThread_ ? text("正在取消全部替换...")
        : (searchThread_ ? text("正在取消搜索...") : text("正在取消比对..."));
    progressBar_->setFormat(cancelText + text(" %p%"));
    progressBar_->setToolTip(cancelText + text("。已比对 ") + comparedLabel_->text()
                             + text("，耗时 ") + elapsedLabel_->text());
    statusLabel_->setText(cancelText);
}

void CompareWindow::swapSides()
{
    if (compareThread_ || searchThread_ || replaceThread_) {
        return;
    }

    const QString path = leftFileEdit_->text();
    leftFileEdit_->setText(rightFileEdit_->text());
    rightFileEdit_->setText(path);

    const QString start = leftStartEdit_->text();
    leftStartEdit_->setText(rightStartEdit_->text());
    rightStartEdit_->setText(start);

    differences_.clear();
    diffOverview_->clearDifferences();
    leftHexEdit_->clearView();
    rightHexEdit_->clearView();
    differencesOnlyAction_->setChecked(false);
    differencesOnlyAction_->setEnabled(false);
    lastLeftPath_.clear();
    lastRightPath_.clear();
    lastReportStatus_ = binaryreport::Running;
    searchPattern_.clear();
    searchMask_.clear();
    searchPath_.clear();
    searchDescription_.clear();
    hasSearchResult_ = false;
    bookmarks_.clear();
    diffOverview_->clearBookmarks();
    restoreBookmarks_ = false;
    hasCurrentLogicalOffset_ = false;
    statusLabel_->setText(text("左右文件及起始位置已互换，请重新开始比对。"));
    setRunning(false);
    saveAutoSession();
}

void CompareWindow::jumpToOffset()
{
    if (lastLeftPath_.isEmpty() || lastRightPath_.isEmpty()) {
        QMessageBox::information(this, text("尚无比对结果"), text("请先完成一次比对，再跳转查看偏移位置。"));
        return;
    }

    quint64 initialOffset = 0;
    const int selected = diffOverview_->selectedIndex();
    if (selected >= 0 && selected < differences_.size()
        && differences_.at(selected).offsetA >= lastOptions_.startOffsetA) {
        initialOffset = differences_.at(selected).offsetA - lastOptions_.startOffsetA;
    }

    bool accepted = false;
    QString raw = QInputDialog::getText(this,
                                        text("跳转到偏移"),
                                        text("相对于比对起点的偏移（十进制或 0x 十六进制）："),
                                        QLineEdit::Normal,
                                        formatHexOffset(initialOffset),
                                        &accepted).trimmed();
    if (!accepted) {
        return;
    }

    int base = 10;
    if (raw.startsWith(text("0x"), Qt::CaseInsensitive)) {
        raw.remove(0, 2);
        base = 16;
    }
    bool ok = false;
    const quint64 logicalOffset = raw.toULongLong(&ok, base);
    if (!ok) {
        QMessageBox::warning(this, text("偏移无效"), text("请输入非负的十进制数，或以 0x 开头的十六进制数。"));
        return;
    }

    const qint64 sizeA = QFileInfo(lastLeftPath_).size();
    const qint64 sizeB = QFileInfo(lastRightPath_).size();
    const quint64 remainA = sizeA >= 0 && static_cast<quint64>(sizeA) >= lastOptions_.startOffsetA
        ? static_cast<quint64>(sizeA) - lastOptions_.startOffsetA
        : 0;
    const quint64 remainB = sizeB >= 0 && static_cast<quint64>(sizeB) >= lastOptions_.startOffsetB
        ? static_cast<quint64>(sizeB) - lastOptions_.startOffsetB
        : 0;
    if (logicalOffset >= remainA && logicalOffset >= remainB) {
        QMessageBox::warning(this, text("偏移超出范围"), text("该偏移已经超出左右文件的可查看范围。"));
        return;
    }

    showOffset(logicalOffset);
    statusLabel_->setText(text("已跳转到逻辑偏移 ") + formatHexOffset(logicalOffset));
}

binaryreport::Data CompareWindow::currentReportData() const
{
    binaryreport::Data data;
    data.reportId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    data.generatedAt = QDateTime::currentDateTime();
    data.leftPath = lastLeftPath_;
    data.rightPath = lastRightPath_;
    data.modifiedA = lastModifiedA_;
    data.modifiedB = lastModifiedB_;
    data.error = lastReportError_;
    data.status = lastReportStatus_;
    data.sizeA = lastSizeA_;
    data.sizeB = lastSizeB_;
    data.totalBytes = lastTotalBytes_;
    data.bytesCompared = lastBytesCompared_;
    data.elapsedMs = lastElapsedMs_;
    data.sizeDifferent = lastSizeDifferent_;
    data.maxDifferencesReached = lastMaxDifferencesReached_;
    data.options = lastOptions_;
    data.differences = differences_;
    return data;
}

void CompareWindow::showReport()
{
    if (lastLeftPath_.isEmpty() || lastRightPath_.isEmpty()) {
        QMessageBox::information(this, text("尚无比对结果"), text("请先完成一次比对，再查看差异报告。"));
        return;
    }
    BinaryReportDialog* dialog = new BinaryReportDialog(currentReportData(), this);
    connect(dialog, &BinaryReportDialog::differenceActivated, this,
            [this, dialog](int index) {
                showBinaryWorkspace();
                showDifference(index);
                dialog->close();
            });
    dialog->show();
    apptheme::applyWindowFrame(dialog, apptheme::isDark());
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
    } else if (current == binaryPage_
               && (leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits())) {
        if (leftHexEdit_->hasEdits()) {
            saveLeftEdits();
        }
        if (rightHexEdit_->hasEdits()) {
            saveRightEdits();
        }
        return;
    }
    saveSession();
}

void CompareWindow::exportReport()
{
    if (lastLeftPath_.isEmpty() || lastRightPath_.isEmpty()) {
        QMessageBox::information(this, text("尚无比对结果"), text("请先完成一次比对，再导出差异报告。"));
        return;
    }

    QString selectedFilter;
    QString path = QFileDialog::getSaveFileName(
        this,
        text("导出差异报告"),
        text("Compare_Difference_Report.html"),
        text("HTML 报告 (*.html);;JSON 报告 (*.json);;CSV 报告 (*.csv)"),
        &selectedFilter);
    if (path.isEmpty()) {
        return;
    }

    QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix != QStringLiteral("html")
        && suffix != QStringLiteral("json")
        && suffix != QStringLiteral("csv")) {
        suffix = selectedFilter.startsWith(QStringLiteral("JSON"))
            ? QStringLiteral("json")
            : selectedFilter.startsWith(QStringLiteral("CSV"))
                ? QStringLiteral("csv")
                : QStringLiteral("html");
        path += QLatin1Char('.') + suffix;
    }

    const binaryreport::Data data = currentReportData();

    QString error;
    bool saved = false;
    if (suffix == QStringLiteral("json")) {
        saved = binaryreport::saveJson(path, data, &error);
    } else if (suffix == QStringLiteral("csv")) {
        saved = binaryreport::saveCsv(path, data, &error);
    } else {
        saved = binaryreport::saveHtml(path, data, &error);
    }
    if (!saved) {
        QMessageBox::warning(this, text("导出失败"), error);
        return;
    }
    statusLabel_->setText(text("差异报告已导出：") + path);
}

void CompareWindow::findBytes()
{
    beginSearch(false, false);
}

void CompareWindow::findNext()
{
    beginSearch(true, false);
}

void CompareWindow::findPrevious()
{
    beginSearch(true, true);
}

void CompareWindow::replaceSearchResult()
{
    if (!hasSearchResult_ || searchPattern_.isEmpty()
            || compareThread_ || searchThread_ || replaceThread_) return;
    HexViewWidget* view = searchTargetLeft_ ? leftHexEdit_ : rightHexEdit_;
    if (view->hasEdits()) {
        QMessageBox::information(this, text("已有未保存修改"),
                                 text("请先保存或撤销当前一侧的字节修改，再替换搜索结果。"));
        return;
    }
    bool accepted = false;
    const QString input = QInputDialog::getText(this,
                                                 text("替换当前匹配"),
                                                 text("输入等长十六进制字节："),
                                                 QLineEdit::Normal,
                                                 QString::fromLatin1(searchPattern_.toHex(' ').toUpper()),
                                                 &accepted);
    if (!accepted) return;
    QByteArray replacement;
    QString error;
    if (!parseHexPattern(input, &replacement, &error)) {
        QMessageBox::warning(this, text("替换内容无效"), error);
        return;
    }
    if (replacement.size() != searchPattern_.size()) {
        QMessageBox::warning(this, text("替换长度不同"),
                             text("当前版本只支持等长替换，以保持后续文件偏移不变。"));
        return;
    }
    const quint64 logicalOffset = lastSearchOffset_ - searchBaseOffset_;
    if (!view->replaceBytes(logicalOffset, replacement)) {
        QMessageBox::warning(this, text("替换失败"), text("匹配范围已失效，请重新搜索。"));
        hasSearchResult_ = false;
        setRunning(false);
        return;
    }
    view->setSearchRange(0, 0);
    hasSearchResult_ = false;
    setRunning(false);
}

void CompareWindow::replaceSearch()
{
    if (!hasSearchResult_ || searchPattern_.isEmpty()
            || compareThread_ || searchThread_ || replaceThread_) return;
    if (leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits()) {
        QMessageBox::information(this, text("已有未保存修改"),
                                 text("请先保存或撤销两侧的字节修改，再执行全部替换。"));
        return;
    }
    bool accepted = false;
    const QString input = QInputDialog::getText(this,
                                                 text("全部替换当前搜索"),
                                                 text("输入十六进制字节；留空表示删除匹配："),
                                                 QLineEdit::Normal,
                                                 QString::fromLatin1(searchPattern_.toHex(' ').toUpper()),
                                                 &accepted);
    if (!accepted) return;
    QByteArray replacement;
    QString error;
    if (!input.trimmed().isEmpty()
            && !parseHexPattern(input, &replacement, &error)) {
        QMessageBox::warning(this, text("替换内容无效"), error);
        return;
    }
    const QString sideName = searchTargetLeft_ ? text("左侧 A") : text("右侧 B");
    if (QMessageBox::question(this,
                              text("确认全部替换"),
                              text("将在%1的当前比较范围内查找全部非重叠匹配并保存修改；"
                                   "替换内容可以改变文件长度。"
                                   "此操作不进入编辑撤销栈；取消或失败不会修改原文件。是否继续？")
                                  .arg(sideName),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) return;

    progressBar_->setValue(0);
    statusLabel_->setText(text("正在全部替换 ") + sideName + text("..."));
    hasSearchResult_ = false;
    recompareAfterReplace_ = false;
    replaceThread_ = new FileReplaceThread(searchPath_, searchPattern_, searchMask_, replacement,
                                           searchBaseOffset_, searchEndOffset_,
                                           8ll * 1024ll * 1024ll, this);
    setRunning(true);
    connect(replaceThread_, &FileReplaceThread::progressUpdated,
            this, [this, sideName](quint64 totalBytes, quint64 bytesProcessed,
                                  quint64 replacements) {
        const quint64 value = totalBytes == 0
            ? 0 : qMin<quint64>(1000, bytesProcessed * 1000 / totalBytes);
        progressBar_->setValue(static_cast<int>(value));
        statusLabel_->setText(text("正在全部替换 ") + sideName + text("：")
                              + formatBytes(bytesProcessed) + text(" / ")
                              + formatBytes(totalBytes) + text("，已替换 ")
                              + QString::number(replacements) + text(" 处"));
    });
    connect(replaceThread_, &FileReplaceThread::replacementCompleted,
            this, [this, sideName](quint64 replacements) {
        progressBar_->setValue(progressBar_->maximum());
        if (replacements == 0) {
            statusLabel_->setText(sideName + text("没有找到可替换的匹配，原文件未修改。"));
        } else {
            statusLabel_->setText(sideName + text("已替换 ")
                                  + QString::number(replacements)
                                  + text(" 处，正在重新比对。"));
            recompareAfterReplace_ = true;
        }
        setRunning(false);
    });
    connect(replaceThread_, &FileReplaceThread::replacementCanceled,
            this, [this](quint64, quint64 bytesProcessed) {
        statusLabel_->setText(text("全部替换已取消，原文件未修改；已处理 ")
                              + formatBytes(bytesProcessed));
        setRunning(false);
    });
    connect(replaceThread_, &FileReplaceThread::replacementFailed,
            this, [this](const QString& failure) {
        statusLabel_->setText(text("全部替换失败，原文件未修改：") + failure);
        setRunning(false);
    });

    FileReplaceThread* runningThread = replaceThread_;
    connect(runningThread, &QThread::finished, this, [this, runningThread]() {
        runningThread->deleteLater();
        if (replaceThread_ == runningThread) replaceThread_ = 0;
        if (recompareAfterReplace_) {
            recompareAfterReplace_ = false;
            startCompare();
        }
    });
    replaceThread_->start();
}

void CompareWindow::toggleBookmark()
{
    if (!hasCurrentLogicalOffset_) {
        return;
    }

    QVector<quint64>::iterator position = std::lower_bound(bookmarks_.begin(),
                                                           bookmarks_.end(),
                                                           currentLogicalOffset_);
    if (position != bookmarks_.end() && *position == currentLogicalOffset_) {
        bookmarks_.erase(position);
        statusLabel_->setText(text("已删除书签：逻辑偏移 ")
                              + formatHexOffset(currentLogicalOffset_));
    } else {
        bookmarks_.insert(position, currentLogicalOffset_);
        statusLabel_->setText(text("已添加书签：逻辑偏移 ")
                              + formatHexOffset(currentLogicalOffset_));
    }
    diffOverview_->setBookmarks(bookmarks_);
    setRunning(false);
    setSessionDirty(activeSessionId_);
    saveAutoSession();
}

void CompareWindow::previousBookmark()
{
    if (bookmarks_.isEmpty()) {
        return;
    }

    QVector<quint64>::const_iterator position = std::lower_bound(bookmarks_.constBegin(),
                                                                 bookmarks_.constEnd(),
                                                                 currentLogicalOffset_);
    if (position == bookmarks_.constBegin()) {
        position = bookmarks_.constEnd();
    }
    --position;
    showOffset(*position);
    statusLabel_->setText(text("书签：逻辑偏移 ") + formatHexOffset(*position));
}

void CompareWindow::nextBookmark()
{
    if (bookmarks_.isEmpty()) {
        return;
    }

    QVector<quint64>::const_iterator position = std::upper_bound(bookmarks_.constBegin(),
                                                                 bookmarks_.constEnd(),
                                                                 currentLogicalOffset_);
    if (position == bookmarks_.constEnd()) {
        position = bookmarks_.constBegin();
    }
    showOffset(*position);
    statusLabel_->setText(text("书签：逻辑偏移 ") + formatHexOffset(*position));
}

void CompareWindow::saveLeftEdits()
{
    saveHexEdits(leftHexEdit_, text("左侧"));
}

void CompareWindow::saveRightEdits()
{
    saveHexEdits(rightHexEdit_, text("右侧"));
}

HexViewWidget* CompareWindow::activeHexView() const
{
    if (rightHexEdit_->hasFocus() || rightHexEdit_->viewport()->hasFocus()) {
        return rightHexEdit_;
    }
    if (leftHexEdit_->hasFocus() || leftHexEdit_->viewport()->hasFocus()
            || !lastLeftPath_.isEmpty()) {
        return leftHexEdit_;
    }
    return 0;
}

void CompareWindow::insertSelectedByte()
{
    HexViewWidget* view = activeHexView();
    if (!view || !view->hasSelection()
            || compareThread_ || searchThread_ || replaceThread_) return;
    if (differencesOnlyAction_->isChecked()) differencesOnlyAction_->setChecked(false);
    if (view->insertBytes(view->selectedLogicalOffset(), QByteArray(1, char(0)))) {
        setRunning(false);
    }
}

void CompareWindow::deleteSelectedByte()
{
    HexViewWidget* view = activeHexView();
    if (!view || !view->hasSelection()
            || compareThread_ || searchThread_ || replaceThread_) return;
    if (differencesOnlyAction_->isChecked()) differencesOnlyAction_->setChecked(false);
    if (view->removeBytes(view->selectedLogicalOffset(), 1)) {
        setRunning(false);
    }
}

void CompareWindow::undoActiveEdit()
{
    HexViewWidget* view = activeHexView();
    if (view && view->undoEdit()) {
        setRunning(false);
    }
}

void CompareWindow::redoActiveEdit()
{
    HexViewWidget* view = activeHexView();
    if (view && view->redoEdit()) {
        setRunning(false);
    }
}

void CompareWindow::saveHexEdits(HexViewWidget* view, const QString& sideName)
{
    if (!view || !view->hasEdits()
            || compareThread_ || searchThread_ || replaceThread_) return;
    if (QMessageBox::question(this,
                              text("保存字节修改"),
                              text("将安全覆盖保存%1文件。原文件仅在完整写入成功后替换，是否继续？").arg(sideName),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) return;
    QString error;
    if (!view->saveEdits(&error)) {
        QMessageBox::critical(this, text("保存失败"), error);
        return;
    }
    statusLabel_->setText(text("%1字节修改已保存。 ").arg(sideName));
    if (!leftHexEdit_->hasEdits() && !rightHexEdit_->hasEdits()) {
        startCompare();
    } else {
        statusLabel_->setText(text("%1字节修改已保存；另一侧仍有未保存修改。 ").arg(sideName));
    }
}

void CompareWindow::clearBookmarks()
{
    bookmarks_.clear();
    diffOverview_->clearBookmarks();
    restoreBookmarks_ = false;
    statusLabel_->setText(text("已清空全部书签。"));
    setRunning(false);
    setSessionDirty(activeSessionId_);
    saveAutoSession();
}

void CompareWindow::beginSearch(bool repeat, bool backwards)
{
    if (compareThread_ || searchThread_ || replaceThread_) {
        return;
    }
    if (lastLeftPath_.isEmpty() || lastRightPath_.isEmpty()) {
        QMessageBox::information(this, text("尚无比对会话"), text("请先完成一次比对，再搜索指定范围。"));
        return;
    }
    if (leftHexEdit_->hasEdits() || rightHexEdit_->hasEdits()) {
        QMessageBox::information(this, text("已有未保存修改"),
                                 text("搜索读取磁盘文件。请先保存或撤销字节修改，再开始搜索。"));
        return;
    }

    if (!repeat) {
        bool accepted = false;
        const QStringList targets = QStringList() << text("左侧文件 A") << text("右侧文件 B");
        const QString target = QInputDialog::getItem(this,
                                                     text("搜索目标"),
                                                     text("选择要搜索的文件："),
                                                     targets,
                                                     searchTargetLeft_ ? 0 : 1,
                                                     false,
                                                     &accepted);
        if (!accepted) {
            return;
        }
        searchTargetLeft_ = target == targets.at(0);

        const QStringList formats = QStringList() << text("十六进制字节") << text("UTF-8 文本");
        const QString format = QInputDialog::getItem(this,
                                                     text("搜索格式"),
                                                     text("选择搜索内容格式："),
                                                     formats,
                                                     0,
                                                     false,
                                                     &accepted);
        if (!accepted) {
            return;
        }

        const QString input = QInputDialog::getText(this,
                                                    text("搜索内容"),
                                                    format == formats.at(0)
                                                        ? text("输入十六进制字节；支持 ??、A?、?F 通配，例如 EB 9? ?? FF：")
                                                        : text("输入 UTF-8 文本："),
                                                    QLineEdit::Normal,
                                                    QString(),
                                                    &accepted);
        if (!accepted) {
            return;
        }

        QByteArray pattern;
        QByteArray mask;
        QString error;
        if (format == formats.at(0)) {
            if (!parseHexSearchPattern(input, &pattern, &mask, &error)) {
                QMessageBox::warning(this, text("搜索内容无效"), error);
                return;
            }
        } else {
            pattern = input.toUtf8();
            if (pattern.isEmpty()) {
                QMessageBox::warning(this, text("搜索内容无效"), text("搜索文本不能为空。"));
                return;
            }
        }

        if (pattern.size() > 1024 * 1024) {
            QMessageBox::warning(this, text("搜索内容过长"), text("单次搜索内容不能超过 1 MB。"));
            return;
        }

        searchPattern_ = pattern;
        searchMask_ = mask;
        searchDescription_ = input;
        searchPath_ = searchTargetLeft_ ? lastLeftPath_ : lastRightPath_;
        searchBaseOffset_ = searchTargetLeft_
            ? lastOptions_.startOffsetA
            : lastOptions_.startOffsetB;

        const qint64 signedSize = QFileInfo(searchPath_).size();
        if (signedSize < 0 || static_cast<quint64>(signedSize) < searchBaseOffset_) {
            QMessageBox::warning(this, text("搜索文件无效"), text("文件不存在、已变化或起始偏移超出文件范围。"));
            return;
        }
        const quint64 fileSize = static_cast<quint64>(signedSize);
        const quint64 available = fileSize - searchBaseOffset_;
        searchEndOffset_ = lastOptions_.compareLength == 0
            ? fileSize
            : searchBaseOffset_ + qMin(lastOptions_.compareLength, available);
        hasSearchResult_ = false;
    } else if (searchPattern_.isEmpty() || !hasSearchResult_) {
        return;
    }

    quint64 startOffset = searchBaseOffset_;
    quint64 endOffset = searchEndOffset_;
    if (repeat) {
        if (backwards) {
            if (lastSearchOffset_ <= searchBaseOffset_) {
                statusLabel_->setText(text("已到搜索范围开头，没有更早的匹配。"));
                setRunning(false);
                return;
            }
            const quint64 overlap = static_cast<quint64>(searchPattern_.size() - 1);
            const quint64 candidateEnd = lastSearchOffset_ > (std::numeric_limits<quint64>::max)() - overlap
                ? (std::numeric_limits<quint64>::max)()
                : lastSearchOffset_ + overlap;
            endOffset = qMin(searchEndOffset_, candidateEnd);
        } else {
            if (lastSearchOffset_ == (std::numeric_limits<quint64>::max)()
                || lastSearchOffset_ + 1 >= searchEndOffset_) {
                statusLabel_->setText(text("已到搜索范围末尾，没有更晚的匹配。"));
                setRunning(false);
                return;
            }
            startOffset = lastSearchOffset_ + 1;
        }
    }

    progressBar_->setValue(0);
    statusLabel_->setText((backwards ? text("正在反向搜索") : text("正在搜索"))
                          + (searchTargetLeft_ ? text("左侧 A：") : text("右侧 B："))
                          + searchDescription_);

    searchThread_ = new FileSearchThread(searchPath_,
                                         searchPattern_,
                                         searchMask_,
                                         startOffset,
                                         endOffset,
                                         8ll * 1024ll * 1024ll,
                                         backwards,
                                         this);
    setRunning(true);
    connect(searchThread_, &FileSearchThread::progressUpdated,
            this, [this, backwards](quint64 totalBytes, quint64 bytesScanned) {
        const quint64 value = totalBytes == 0
            ? 0
            : qMin<quint64>(1000, bytesScanned * 1000 / totalBytes);
        progressBar_->setValue(static_cast<int>(value));
        statusLabel_->setText((backwards ? text("正在反向搜索") : text("正在搜索"))
                              + (searchTargetLeft_ ? text("左侧 A，已扫描 ") : text("右侧 B，已扫描 "))
                              + formatBytes(bytesScanned)
                              + text(" / ")
                              + formatBytes(totalBytes));
    });
    connect(searchThread_, &FileSearchThread::searchCompleted,
            this, [this, repeat, backwards](bool found, quint64 offset, quint64) {
        progressBar_->setValue(progressBar_->maximum());
        if (found || !repeat) {
            hasSearchResult_ = found;
        }
        if (found) {
            lastSearchOffset_ = offset;
            const quint64 logicalOffset = offset - searchBaseOffset_;
            showOffset(logicalOffset,
                       searchTargetLeft_,
                       !searchTargetLeft_,
                       offset,
                       static_cast<quint64>(searchPattern_.size()));
            statusLabel_->setText(text("搜索命中：")
                                  + (searchTargetLeft_ ? text("A ") : text("B "))
                                  + formatHexOffset(offset)
                                  + text("，逻辑偏移 ")
                                  + formatHexOffset(logicalOffset));
        } else {
            statusLabel_->setText(repeat
                                      ? (backwards
                                             ? text("已到搜索范围开头，没有更早的匹配。")
                                             : text("已到搜索范围末尾，没有更晚的匹配。"))
                                      : text("搜索完成：指定范围内没有找到匹配内容。"));
        }
        setRunning(false);
    });
    connect(searchThread_, &FileSearchThread::searchCanceled,
            this, [this](quint64 bytesScanned) {
        statusLabel_->setText(text("搜索已取消，已扫描 ") + formatBytes(bytesScanned));
        setRunning(false);
    });
    connect(searchThread_, &FileSearchThread::searchFailed,
            this, [this](const QString& error) {
        hasSearchResult_ = false;
        statusLabel_->setText(text("搜索失败：") + error);
        setRunning(false);
    });

    FileSearchThread* runningThread = searchThread_;
    connect(runningThread, &QThread::finished, this, [this, runningThread]() {
        runningThread->deleteLater();
        if (searchThread_ == runningThread) {
            searchThread_ = 0;
        }
    });
    searchThread_->start();
}

bool CompareWindow::parseHexPattern(const QString& input,
                                    QByteArray* pattern,
                                    QString* error) const
{
    QByteArray mask;
    if (!parseHexSearchPattern(input, pattern, &mask, error)) return false;
    if (!mask.isEmpty()) {
        *error = text("替换内容必须是确定的十六进制字节，不能包含 ? 通配符。");
        return false;
    }
    return true;
}

bool CompareWindow::parseHexSearchPattern(const QString& input,
                                          QByteArray* pattern,
                                          QByteArray* mask,
                                          QString* error) const
{
    QString normalized = input.trimmed();
    normalized.replace(text("0x"), QString(), Qt::CaseInsensitive);

    QString digits;
    for (int i = 0; i < normalized.size(); ++i) {
        const QChar value = normalized.at(i);
        if (value.isSpace()
            || value == QLatin1Char(',')
            || value == QLatin1Char(':')
            || value == QLatin1Char('-')
            || value == QLatin1Char('_')) {
            continue;
        }
        if (!(value == QLatin1Char('?')
              || (value >= QLatin1Char('0') && value <= QLatin1Char('9'))
              || (value >= QLatin1Char('a') && value <= QLatin1Char('f'))
              || (value >= QLatin1Char('A') && value <= QLatin1Char('F')))) {
            *error = text("搜索内容只能包含 0-9、A-F、? 和分隔符。" );
            return false;
        }
        digits += value;
    }

    if (digits.isEmpty() || digits.size() % 2 != 0) {
        *error = text("十六进制内容不能为空，并且每个字节必须包含两位数字。" );
        return false;
    }

    pattern->clear();
    mask->clear();
    pattern->reserve(digits.size() / 2);
    mask->reserve(digits.size() / 2);
    bool hasWildcard = false;
    for (int i = 0; i < digits.size(); i += 2) {
        const QChar high = digits.at(i);
        const QChar low = digits.at(i + 1);
        bool highOk = high == QLatin1Char('?');
        bool lowOk = low == QLatin1Char('?');
        const uint highValue = highOk ? 0u : QString(high).toUInt(&highOk, 16);
        const uint lowValue = lowOk ? 0u : QString(low).toUInt(&lowOk, 16);
        if (!highOk || !lowOk) {
            *error = text("十六进制搜索内容无法解析。" );
            return false;
        }
        const unsigned char maskByte = static_cast<unsigned char>(
            (high == QLatin1Char('?') ? 0x00u : 0xF0u)
            | (low == QLatin1Char('?') ? 0x00u : 0x0Fu));
        const unsigned char patternByte = static_cast<unsigned char>(
            (highValue << 4) | lowValue);
        pattern->append(static_cast<char>(patternByte));
        mask->append(static_cast<char>(maskByte));
        hasWildcard = hasWildcard || maskByte != 0xFFu;
    }
    if (!hasWildcard) mask->clear();
    return true;
}

void CompareWindow::updateCompareProgress(quint64 totalBytes,
                                          quint64 bytesCompared,
                                          quint64 differencesFound)
{
    lastTotalBytes_ = totalBytes;
    lastBytesCompared_ = bytesCompared;
    const qint64 elapsedMs = timer_.isValid() ? timer_.elapsed() : 0;
    const bool firstVisibleProgress = lastProgressMs_ < 0 && bytesCompared > 0;
    const bool finished = totalBytes > 0 && bytesCompared >= totalBytes;
    if (!firstVisibleProgress && !finished
        && lastProgressMs_ >= 0
        && elapsedMs - lastProgressMs_ < kBinaryProgressMs) {
        return;
    }
    lastProgressMs_ = elapsedMs;
    updateLabels(totalBytes, bytesCompared, differencesFound);
    statusLabel_->setText(text("正在比较文件，请勿关闭窗口"));
    statusLabel_->setToolTip(progressBar_->toolTip());
}

void CompareWindow::compareCompleted(quint64 totalBytes,
                                     quint64 bytesCompared,
                                     bool equal,
                                     bool sizeDifferent,
                                     bool maxDifferencesReached,
                                     const QVector<bincompare::DifferenceRange>& differences)
{
    const bool dynamicResult = binaryRecompareTempDir_ != 0;
    QString dynamicCompletionText;
    binaryResultStale_ = false;
    lastTotalBytes_ = totalBytes;
    lastBytesCompared_ = bytesCompared;
    lastElapsedMs_ = static_cast<quint64>(qMax<qint64>(0, timer_.elapsed()));
    lastSizeDifferent_ = sizeDifferent;
    lastMaxDifferencesReached_ = maxDifferencesReached;
    lastReportError_.clear();
    differences_ = differences;
    updateHexDiffs();
    updateDifferenceOverview(totalBytes);

    if (equal) {
        lastReportStatus_ = binaryreport::CompletedEqual;
        statusLabel_->setText(text("比对完成：两个文件在指定范围内完全相同。"));
    } else if (maxDifferencesReached && lastOptions_.stopAfterMaxDifferences) {
        lastReportStatus_ = binaryreport::StoppedAtLimit;
        statusLabel_->setText(text("比对提前停止：至少发现并保留前 %1 处差异，后续范围尚未扫描。可关闭“达到保留上限后提前停止”后重新完整扫描。")
                                  .arg(differences_.size()));
    } else if (maxDifferencesReached) {
        lastReportStatus_ = binaryreport::CompletedDifferent;
        statusLabel_->setText(text("比对完成：已扫描全部范围；至少发现 %1 处差异，当前保留前 %2 处。可在高级参数中调整保留上限或导出当前结果。")
                                  .arg(differences_.size())
                                  .arg(differences_.size()));
    } else if (sizeDifferent) {
        lastReportStatus_ = binaryreport::CompletedDifferent;
        statusLabel_->setText(text("比对完成：内容或长度不同，已列出差异段。"));
    } else {
        lastReportStatus_ = binaryreport::CompletedDifferent;
        statusLabel_->setText(text("比对完成：内容不同，已列出差异段。"));
    }
    updateLabels(totalBytes, bytesCompared, static_cast<quint64>(differences.size()));

    if (dynamicResult) {
        statusLabel_->setText((binaryUsesEdits_
                                   ? text("动态重比完成（当前未保存内容）：")
                                   : text("动态重比完成："))
                              + statusLabel_->text());
        dynamicCompletionText = statusLabel_->text();
    }

    setRunning(false);
    if (!differences_.isEmpty()) {
        showDifference(0);
    }
    if (!dynamicCompletionText.isEmpty()) {
        statusLabel_->setText(dynamicCompletionText);
    }
}

void CompareWindow::compareCanceled(quint64 totalBytes,
                                    quint64 bytesCompared,
                                    const QVector<bincompare::DifferenceRange>& differences)
{
    const bool dynamicResult = binaryRecompareTempDir_ != 0;
    binaryResultStale_ = dynamicResult;
    lastReportStatus_ = binaryreport::Canceled;
    lastTotalBytes_ = totalBytes;
    lastBytesCompared_ = bytesCompared;
    lastElapsedMs_ = static_cast<quint64>(qMax<qint64>(0, timer_.elapsed()));
    lastMaxDifferencesReached_ = false;
    lastReportError_.clear();
    differences_ = differences;
    updateHexDiffs();
    updateDifferenceOverview(totalBytes);
    updateLabels(totalBytes, bytesCompared, static_cast<quint64>(differences.size()));
    statusLabel_->setText(dynamicResult
                              ? text("动态重比已取消；旧差异仍然失效，请继续编辑或保存后按 F5 重新比较。")
                              : text("已取消比对，当前列表保留已找到的差异段。"));
    setRunning(false);
}

void CompareWindow::compareFailed(const QString& error,
                                  quint64 totalBytes,
                                  quint64 bytesCompared,
                                  const QVector<bincompare::DifferenceRange>& differences)
{
    const bool dynamicResult = binaryRecompareTempDir_ != 0;
    binaryResultStale_ = dynamicResult;
    lastReportStatus_ = binaryreport::Failed;
    lastTotalBytes_ = totalBytes;
    lastBytesCompared_ = bytesCompared;
    lastElapsedMs_ = static_cast<quint64>(qMax<qint64>(0, timer_.elapsed()));
    lastMaxDifferencesReached_ = false;
    lastReportError_ = error;
    differences_ = differences;
    updateHexDiffs();
    updateDifferenceOverview(totalBytes);
    updateLabels(totalBytes, bytesCompared, static_cast<quint64>(differences.size()));
    statusLabel_->setText(dynamicResult
                              ? text("动态重比失败，旧差异仍然失效：") + error
                              : text("比对失败：") + error);
    workflowux::setRetryState(startButton_, text("重新比较"), true);
    setRunning(false);
}

void CompareWindow::showDifference(int index)
{
    if (index < 0 || index >= differences_.size()) {
        return;
    }
    diffOverview_->setSelectedIndex(index);
    showBytes(differences_.at(index));
}

void CompareWindow::setRunning(bool running)
{
    leftHexEdit_->setEditingEnabled(!running);
    rightHexEdit_->setEditingEnabled(!running);
    leftFileEdit_->setEnabled(!running);
    rightFileEdit_->setEnabled(!running);
    leftFileButton_->setEnabled(!running);
    rightFileButton_->setEnabled(!running);
    leftStartEdit_->setEnabled(!running);
    rightStartEdit_->setEnabled(!running);
    compareLengthEdit_->setEnabled(!running);
    lineBytesEdit_->setEnabled(!running);
    blockSizeEdit_->setEnabled(!running);
    showAllDiffCheck_->setEnabled(!running);
    maxDiffEdit_->setEnabled(!running && !showAllDiffCheck_->isChecked());
    stopAtMaxCheck_->setEnabled(!running && !showAllDiffCheck_->isChecked());
    differencesOnlyAction_->setEnabled(!running && !differences_.isEmpty());
    saveLeftEditsAction_->setEnabled(!running && leftHexEdit_->hasEdits());
    saveRightEditsAction_->setEnabled(!running && rightHexEdit_->hasEdits());
    insertByteAction_->setEnabled(!running && !lastLeftPath_.isEmpty());
    deleteByteAction_->setEnabled(!running && !lastLeftPath_.isEmpty());
    undoEditAction_->setEnabled(!running
                                && (leftHexEdit_->canUndoEdit() || rightHexEdit_->canUndoEdit()));
    redoEditAction_->setEnabled(!running
                                && (leftHexEdit_->canRedoEdit() || rightHexEdit_->canRedoEdit()));
    binaryStartAction_->setEnabled(!running);
    cancelButton_->setVisible(running);
    binaryCancelAction_->setEnabled(running);
    const int currentSessionIndex = activeSessionIndex();
    saveSessionAction_->setEnabled(!running && currentSessionIndex >= 0);
    saveSessionAsAction_->setEnabled(!running && currentSessionIndex >= 0);
    loadSessionAction_->setEnabled(!running);
    lockSessionAction_->setEnabled(
        !running && currentSessionIndex >= 0
        && !sessions_.at(currentSessionIndex).savedPath.isEmpty());
    binaryCompareAction_->setEnabled(!running);
    folderCompareAction_->setEnabled(!running);
    textCompareAction_->setEnabled(!running);
    textMergeAction_->setEnabled(!running);
    folderMergeAction_->setEnabled(!running);
    imageCompareAction_->setEnabled(!running);
    archiveCompareAction_->setEnabled(!running);
    tableCompareAction_->setEnabled(!running);
    executableCompareAction_->setEnabled(!running);
    mediaCompareAction_->setEnabled(!running);
    registryCompareAction_->setEnabled(!running);
    if (!running) {
        updateFormatActions();
    }
    swapAction_->setEnabled(!running);
    jumpAction_->setEnabled(!running && !lastLeftPath_.isEmpty());
    const bool hasCurrentResult = !binaryResultStale_
        && lastReportStatus_ != binaryreport::Running;
    viewReportAction_->setEnabled(!running && hasCurrentResult && !lastLeftPath_.isEmpty());
    exportAction_->setEnabled(!running && hasCurrentResult && !lastLeftPath_.isEmpty());
    const bool canSearchSavedFiles = !running && !binaryResultStale_
        && !leftHexEdit_->hasEdits() && !rightHexEdit_->hasEdits()
        && !lastLeftPath_.isEmpty();
    findAction_->setEnabled(canSearchSavedFiles);
    findNextAction_->setEnabled(!running && hasSearchResult_ && !searchPattern_.isEmpty());
    findPreviousAction_->setEnabled(!running && hasSearchResult_ && !searchPattern_.isEmpty());
    replaceAction_->setEnabled(!running && hasSearchResult_ && !searchPattern_.isEmpty());
    replaceAllAction_->setEnabled(!running && hasSearchResult_ && !searchPattern_.isEmpty());
    toggleBookmarkAction_->setEnabled(!running && hasCurrentLogicalOffset_);
    previousBookmarkAction_->setEnabled(!running && !bookmarks_.isEmpty());
    nextBookmarkAction_->setEnabled(!running && !bookmarks_.isEmpty());
    clearBookmarksAction_->setEnabled(!running && !bookmarks_.isEmpty());
    if (currentSessionIndex >= 0) {
        updateSessionTab(currentSessionIndex);
    }
}

bool CompareWindow::buildCompareOptions(bincompare::CompareOptions* options, QString* error) const
{
    quint64 value = 0;
    if (!parseU64(leftStartEdit_, text("A 起始位置"), &value, error)) {
        return false;
    }
    options->startOffsetA = value;

    if (!parseU64(rightStartEdit_, text("B 起始位置"), &value, error)) {
        return false;
    }
    options->startOffsetB = value;

    if (!parseU64(compareLengthEdit_, text("比对长度"), &value, error)) {
        return false;
    }
    options->compareLength = value;

    if (!parseU64(lineBytesEdit_, text("每行字节数"), &value, error)) {
        return false;
    }
    if (value == 0 || value > 256) {
        *error = text("每行字节数必须在 1 到 256 之间。");
        return false;
    }

    if (!parseU64(blockSizeEdit_, text("读取块大小 MB"), &value, error)) {
        return false;
    }
    if (value == 0 || value > 1024) {
        *error = text("读取块大小必须在 1 到 1024 MB 之间。");
        return false;
    }
    options->bufferSize = static_cast<std::size_t>(value * 1024ull * 1024ull);
    // Keep the scan chunk independent from the UI refresh cadence.  The
    // compare core publishes progress at this interval, while the window
    // throttles repainting separately in updateCompareProgress().
    options->progressIntervalBytes = static_cast<std::uint64_t>(options->bufferSize);

    if (showAllDiffCheck_->isChecked()) {
        options->maxDifferences = 0;
        options->stopAfterMaxDifferences = false;
    } else {
        if (!parseU64(maxDiffEdit_, text("最大差异段"), &value, error)) {
            return false;
        }
        if (value == 0) {
            *error = text("最大差异段必须大于 0，或勾选“显示全部差异段”。");
            return false;
        }
        if (value > static_cast<quint64>((std::numeric_limits<std::size_t>::max)())) {
            *error = text("最大差异段过大。");
            return false;
        }
        options->maxDifferences = static_cast<std::size_t>(value);
        options->stopAfterMaxDifferences = stopAtMaxCheck_->isChecked();
    }
    options->sampleBytes = 64;

    return true;
}

bool CompareWindow::parseU64(const QLineEdit* edit,
                                const QString& name,
                                quint64* value,
                                QString* error) const
{
    bool ok = false;
    const QString raw = edit->text().trimmed();
    *value = raw.toULongLong(&ok, 10);
    if (!ok) {
        *error = name + text("必须是非负整数。");
        return false;
    }
    return true;
}

void CompareWindow::updateLabels(quint64 totalBytes,
                                 quint64 bytesCompared,
                                 quint64 differencesFound)
{
    if (totalBytes > 0) {
        const quint64 value = qMin<quint64>(1000, bytesCompared * 1000 / totalBytes);
        progressBar_->setValue(static_cast<int>(value));
        comparedLabel_->setText(formatBytes(bytesCompared) + text(" / ") + formatBytes(totalBytes));
    } else {
        progressBar_->setValue(0);
        comparedLabel_->setText(formatBytes(bytesCompared));
    }

    if (lastReportStatus_ == binaryreport::CompletedEqual
        || lastReportStatus_ == binaryreport::CompletedDifferent) {
        progressBar_->setValue(progressBar_->maximum());
    }
    const double elapsedMs = timer_.isValid() ? timer_.elapsed() : 0.0;
    const double seconds = qMax(0.001, elapsedMs / 1000.0);
    const double mbPerSecond = (bytesCompared / 1024.0 / 1024.0) / seconds;
    speedLabel_->setText(QString::number(mbPerSecond, 'f', 2) + text(" MB/s"));
    diffCountLabel_->setText(QString::number(differencesFound));
    elapsedLabel_->setText(QString::number(seconds, 'f', 1) + text(" s"));
    QString lengthDifferenceText;
    if (lastOptions_.compareLength == 0 && lastReportStatus_ == binaryreport::Running) {
        const quint64 remainA = lastOptions_.startOffsetA <= lastSizeA_
            ? lastSizeA_ - lastOptions_.startOffsetA
            : 0;
        const quint64 remainB = lastOptions_.startOffsetB <= lastSizeB_
            ? lastSizeB_ - lastOptions_.startOffsetB
            : 0;
        const quint64 shorter = qMin(remainA, remainB);
        const quint64 longer = qMax(remainA, remainB);
        if (longer > shorter) {
            lengthDifferenceText = text("，长度差异 ") + formatBytes(longer - shorter)
                + text(" 将在完成时标记");
        }
    }
    const int percent = progressBar_->maximum() > 0
        ? progressBar_->value() * 100 / progressBar_->maximum()
        : 0;
    QString progressFormat;
    switch (lastReportStatus_) {
    case binaryreport::Running: progressFormat = text("比较中 %p%"); break;
    case binaryreport::CompletedEqual:
    case binaryreport::CompletedDifferent: progressFormat = text("已完成 %p%"); break;
    case binaryreport::StoppedAtLimit: progressFormat = text("已提前停止 %p%"); break;
    case binaryreport::Canceled: progressFormat = text("已取消 %p%"); break;
    case binaryreport::Failed: progressFormat = text("比较失败 %p%"); break;
    }
    const QString progressToolTip = totalBytes > 0
        ? text("进度 %1% · 已比对 %2，速度 %3，差异 %4，耗时 %5%6")
              .arg(percent)
              .arg(comparedLabel_->text())
              .arg(speedLabel_->text())
              .arg(diffCountLabel_->text())
              .arg(elapsedLabel_->text())
              .arg(lengthDifferenceText)
        : text("进度 %1% · 已比对 %2，速度 %3，差异 %4，耗时 %5")
              .arg(percent)
              .arg(formatBytes(bytesCompared))
              .arg(speedLabel_->text())
              .arg(diffCountLabel_->text())
              .arg(elapsedLabel_->text());
    progressBar_->setFormat(progressFormat);
    progressBar_->setToolTip(progressToolTip);
}

void CompareWindow::setBinaryInfo()
{
    const auto describeFile = [this](const QString& path, const QString& emptyText) {
        const QString trimmedPath = path.trimmed();
        if (trimmedPath.isEmpty()) {
            return emptyText;
        }
        const QFileInfo info(trimmedPath);
        if (!info.exists() || !info.isFile()) {
            return emptyText + text(" · 文件不存在");
        }
        const QString modified = info.lastModified().toString(QStringLiteral("yyyy/M/d h:mm:ss AP"));
        const QString lineBytes = lineBytesEdit_->text().trimmed().isEmpty()
            ? QStringLiteral("16")
            : lineBytesEdit_->text().trimmed();
        return modified
            + text("   ")
            + QString::number(info.size())
            + text(" 字节   二进制   ")
            + lineBytes
            + text(" 字节/行");
    };
    leftPaneInfoLabel_->setText(describeFile(
        leftFileEdit_->text(), text("A：选择文件后显示时间、大小和行宽")));
    rightPaneInfoLabel_->setText(describeFile(
        rightFileEdit_->text(), text("B：选择文件后显示时间、大小和行宽")));
    leftPaneInfoLabel_->setToolTip(leftPaneInfoLabel_->text());
    rightPaneInfoLabel_->setToolTip(rightPaneInfoLabel_->text());
}

void CompareWindow::updateDifferenceOverview(quint64 totalBytes)
{
    diffOverview_->setDifferences(differences_, lastOptions_, totalBytes);
}

void CompareWindow::updateHexDiffs()
{
    QVector<QPair<quint64, quint64> > leftRanges;
    QVector<QPair<quint64, quint64> > rightRanges;
    leftRanges.reserve(differences_.size());
    rightRanges.reserve(differences_.size());
    for (int i = 0; i < differences_.size(); ++i) {
        const bincompare::DifferenceRange& difference = differences_.at(i);
        if (difference.offsetA >= lastOptions_.startOffsetA && difference.lengthA > 0) {
            leftRanges.append(qMakePair(difference.offsetA - lastOptions_.startOffsetA,
                                        difference.lengthA));
        }
        if (difference.offsetB >= lastOptions_.startOffsetB && difference.lengthB > 0) {
            rightRanges.append(qMakePair(difference.offsetB - lastOptions_.startOffsetB,
                                         difference.lengthB));
        }
    }
    leftHexEdit_->setDifferenceRanges(leftRanges);
    rightHexEdit_->setDifferenceRanges(rightRanges);
    differencesOnlyAction_->setEnabled(!leftRanges.isEmpty() || !rightRanges.isEmpty());
    if (leftRanges.isEmpty() && rightRanges.isEmpty()) {
        differencesOnlyAction_->setChecked(false);
    }
}

quint64 CompareWindow::mapAtoB(quint64 logicalOffset) const
{
    quint64 anchorA = 0;
    quint64 anchorB = 0;
    for (int i = 0; i < differences_.size(); ++i) {
        const bincompare::DifferenceRange& difference = differences_.at(i);
        if (difference.offsetA < lastOptions_.startOffsetA
            || difference.offsetB < lastOptions_.startOffsetB) {
            continue;
        }
        const quint64 startA = difference.offsetA - lastOptions_.startOffsetA;
        const quint64 startB = difference.offsetB - lastOptions_.startOffsetB;
        if (logicalOffset < startA) {
            return anchorB + (logicalOffset - anchorA);
        }
        if (difference.lengthA > 0 && logicalOffset - startA < difference.lengthA) {
            return startB;
        }
        anchorA = startA + difference.lengthA;
        anchorB = startB + difference.lengthB;
    }
    return anchorB + (logicalOffset - anchorA);
}

quint64 CompareWindow::mapBtoA(quint64 logicalOffset) const
{
    quint64 anchorA = 0;
    quint64 anchorB = 0;
    for (int i = 0; i < differences_.size(); ++i) {
        const bincompare::DifferenceRange& difference = differences_.at(i);
        if (difference.offsetA < lastOptions_.startOffsetA
            || difference.offsetB < lastOptions_.startOffsetB) {
            continue;
        }
        const quint64 startA = difference.offsetA - lastOptions_.startOffsetA;
        const quint64 startB = difference.offsetB - lastOptions_.startOffsetB;
        if (logicalOffset < startB) {
            return anchorA + (logicalOffset - anchorB);
        }
        if (difference.lengthB > 0 && logicalOffset - startB < difference.lengthB) {
            return startA;
        }
        anchorA = startA + difference.lengthA;
        anchorB = startB + difference.lengthB;
    }
    return anchorA + (logicalOffset - anchorB);
}

void CompareWindow::showBytes(const bincompare::DifferenceRange& range)
{
    const quint64 logicalOffsetA = range.offsetA >= lastOptions_.startOffsetA
        ? range.offsetA - lastOptions_.startOffsetA
        : 0;
    const quint64 logicalOffsetB = range.offsetB >= lastOptions_.startOffsetB
        ? range.offsetB - lastOptions_.startOffsetB
        : 0;
    currentLogicalOffset_ = logicalOffsetA;
    hasCurrentLogicalOffset_ = true;

    bool ok = false;
    const quint64 lineBytes64 = lineBytesEdit_->text().trimmed().toULongLong(&ok);
    const int lineBytes = ok && lineBytes64 > 0 && lineBytes64 <= 256
        ? static_cast<int>(lineBytes64)
        : 16;

    leftHexEdit_->setLineBytes(lineBytes);
    rightHexEdit_->setLineBytes(lineBytes);
    leftHexEdit_->setCurrentRange(logicalOffsetA, range.lengthA);
    rightHexEdit_->setCurrentRange(logicalOffsetB, range.lengthB);
    leftHexEdit_->setSearchRange(0, 0);
    rightHexEdit_->setSearchRange(0, 0);
    synchronizingScroll_ = true;
    leftHexEdit_->scrollOffset(logicalOffsetA);
    rightHexEdit_->scrollOffset(logicalOffsetB);
    synchronizingScroll_ = false;
    diffOverview_->setViewport(leftHexEdit_->firstOffset(),
                               leftHexEdit_->visibleByteCount());

    const quint64 lineLogical = (logicalOffsetA / static_cast<quint64>(lineBytes))
        * static_cast<quint64>(lineBytes);
    const quint64 lineNumber = lineLogical / static_cast<quint64>(lineBytes) + 1;
    statusLabel_->setText(text("当前差异：第 ")
                          + QString::number(lineNumber)
                          + text(" 行，A ")
                          + formatHexOffset(range.offsetA)
                          + text("，B ")
                          + formatHexOffset(range.offsetB)
                          + text("，A 长度 ")
                          + formatBytes(range.lengthA)
                          + text("，B 长度 ")
                          + formatBytes(range.lengthB));
}

void CompareWindow::showOffset(quint64 logicalOffset,
                               bool highlightLeft,
                               bool highlightRight,
                               quint64 highlightOffset,
                               quint64 highlightLength,
                               quint64 currentLength)
{
    currentLogicalOffset_ = logicalOffset;
    hasCurrentLogicalOffset_ = true;
    bool ok = false;
    const quint64 lineBytes64 = lineBytesEdit_->text().trimmed().toULongLong(&ok);
    const int lineBytes = ok && lineBytes64 > 0 && lineBytes64 <= 256
        ? static_cast<int>(lineBytes64)
        : 16;

    const quint64 leftLogical = highlightRight ? mapBtoA(logicalOffset) : logicalOffset;
    const quint64 rightLogical = highlightRight ? logicalOffset : mapAtoB(logicalOffset);
    leftHexEdit_->setLineBytes(lineBytes);
    rightHexEdit_->setLineBytes(lineBytes);
    leftHexEdit_->setCurrentRange(leftLogical, currentLength);
    rightHexEdit_->setCurrentRange(rightLogical, currentLength);
    leftHexEdit_->setSearchRange(highlightLeft ? highlightOffset : 0,
                                 highlightLeft ? highlightLength : 0);
    rightHexEdit_->setSearchRange(highlightRight ? highlightOffset : 0,
                                  highlightRight ? highlightLength : 0);
    synchronizingScroll_ = true;
    leftHexEdit_->scrollOffset(leftLogical);
    rightHexEdit_->scrollOffset(rightLogical);
    synchronizingScroll_ = false;
    diffOverview_->setViewport(leftHexEdit_->firstOffset(),
                               leftHexEdit_->visibleByteCount());
}

QString CompareWindow::formatHexOffset(quint64 value) const
{
    return QString::number(value, 16).rightJustified(8, QLatin1Char('0')).toUpper();
}

QString CompareWindow::formatBytes(quint64 bytes) const
{
    static const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    return QString::number(value, 'f', unit == 0 ? 0 : 2)
        + QLatin1Char(' ')
        + QLatin1String(units[unit]);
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
    if (current == binaryPage_) {
        if (!viewReportAction_ || !viewReportAction_->isEnabled()) {
            QMessageBox::information(this, text(exportPdf ? "导出 PDF" : "打印预览"),
                                     text("当前二进制会话暂无可打印的比较结果，请先完成比较。"));
            return;
        }
        printbus::PrintJob job;
        job.title = text("二进制差异报告");
        job.html = binaryreport::buildHtml(currentReportData());
        job.suggestedPdfName = QStringLiteral("Compare_Binary_Report.pdf");
        if (exportPdf) {
            QString savedPath;
            if (printbus::promptExportPdf(this, job, &savedPath)) {
                statusLabel_->setText(text("二进制差异 PDF 已保存：") + QDir::toNativeSeparators(savedPath));
            }
        } else {
            printbus::preview(this, job);
        }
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

    const apptheme::Tokens tk = apptheme::tokens(dark);
    QPalette overviewPalette = diffOverview_->palette();
    overviewPalette.setColor(QPalette::Base, tk.surface);
    overviewPalette.setColor(QPalette::AlternateBase, tk.elevated);
    overviewPalette.setColor(QPalette::Mid, tk.border);
    overviewPalette.setColor(QPalette::Highlight, tk.accent);
    diffOverview_->setPalette(overviewPalette);
    diffOverview_->setDifferenceColors(
        dark ? QColor(248, 113, 113) : QColor(239, 68, 68),
        tk.accent);
    diffOverview_->update();

    if (sessionTabs_) {
        for (int i = 0; i < sessionTabs_->count(); ++i) {
            if (QWidget* btn = sessionTabs_->tabButton(i, QTabBar::RightSide)) {
                btn->update();
            }
        }
        sessionTabs_->update();
    }

    const QFont mono = apptheme::monoFont();
    const QList<HexViewWidget*> hexViews = findChildren<HexViewWidget*>();
    for (HexViewWidget* hv : hexViews) {
        hv->setFont(mono);
        hv->viewport()->update();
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

    startButton_->setObjectName(text("primaryButton"));
    cancelButton_->setObjectName(text("cancelButton"));
    startButton_->style()->unpolish(startButton_);
    startButton_->style()->polish(startButton_);
    cancelButton_->style()->unpolish(cancelButton_);
    cancelButton_->style()->polish(cancelButton_);
    emit themeChanged();
}
