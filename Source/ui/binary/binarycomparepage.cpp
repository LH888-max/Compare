#include "binarycomparepage.h"
#include "apptheme.h"
#include "asynctaskhost.h"
#include "binarysession.h"
#include "comparesession.h"
#include "diffoverviewwidget.h"
#include "filecomparer.h"
#include "hexinspectorbar.h"
#include "hexsearchbar.h"
#include "hexviewwidget.h"
#include "responsivecommandbar.h"

#include <QAction>
#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyle>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace {

inline QString text(const char* utf8)
{
    return QString::fromUtf8(utf8);
}

const qint64 kBinaryProgressMs = 150;
const int kBinaryRecompareMs = 350;
const quint64 kBinaryRecompareLimit = 4ull * 1024ull * 1024ull;

QLineEdit* makeParamEdit(QWidget* parent, const QString& initial)
{
    auto* edit = new QLineEdit(initial, parent);
    edit->setMaximumWidth(84);
    edit->setFixedHeight(24);
    return edit;
}

QSettings binaryPrefSettings()
{
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope,
                     QStringLiteral("LiHao"), QStringLiteral("Compare"));
}

} // namespace

BinaryComparePage::BinaryComparePage(QWidget* parent,
                                     const workflowux::AppMenus& menus)
    : QWidget(parent),
      leftFileEdit_(new QLineEdit(this)),
      rightFileEdit_(new QLineEdit(this)),
      leftStartEdit_(makeParamEdit(this, QStringLiteral("0"))),
      rightStartEdit_(makeParamEdit(this, QStringLiteral("0"))),
      compareLengthEdit_(makeParamEdit(this, QStringLiteral("0"))),
      lineBytesEdit_(makeParamEdit(this, QStringLiteral("16"))),
      blockSizeEdit_(makeParamEdit(this, QStringLiteral("64"))),
      maxDiffEdit_(makeParamEdit(this, QStringLiteral("2000"))),
      showAllDiffCheck_(new QCheckBox(text("显示全部差异段"), this)),
      stopAtMaxCheck_(new QCheckBox(text("达到差异上限后停止扫描"), this)),
      showAsciiCheck_(new QCheckBox(text("ASCII 列"), this)),
      leftFileButton_(new QPushButton(text("浏览..."), this)),
      rightFileButton_(new QPushButton(text("浏览..."), this)),
      startButton_(new QPushButton(text("重新比较"), this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      leftPaneInfoLabel_(new QLabel(this)),
      rightPaneInfoLabel_(new QLabel(this)),
      diffOverview_(new DiffOverviewWidget(this)),
      leftHexEdit_(new HexViewWidget(this)),
      rightHexEdit_(new HexViewWidget(this)),
      searchBar_(new HexSearchBar(this)),
      inspectorBar_(new HexInspectorBar(this)),
      recompareTimer_(new QTimer(this))
{
    qRegisterMetaType<QVector<bincompare::DifferenceRange> >("QVector<bincompare::DifferenceRange>");
    setObjectName(QStringLiteral("binaryWorkflowPage"));

    auto* binaryStatus = new workflowux::ShellStatus(
        text("请选择左右两个二进制文件"), this);
    progressBar_ = binaryStatus->progressBar();
    statusLabel_ = binaryStatus->messageLabel();
    comparedLabel_ = binaryStatus->addMetric(text("已比对"), text("-"));
    speedLabel_ = binaryStatus->addMetric(text("速度"), text("-"));
    diffCountLabel_ = binaryStatus->addMetric(text("差异"), text("0"));
    elapsedLabel_ = binaryStatus->addMetric(text("耗时"), text("0 s"));

    leftFileEdit_->setPlaceholderText(text("选择左侧文件 A"));
    rightFileEdit_->setPlaceholderText(text("选择右侧文件 B"));
    stopAtMaxCheck_->setChecked(false);
    showAllDiffCheck_->setChecked(false);
    showAsciiCheck_->setChecked(true);
    leftStartEdit_->setObjectName(QStringLiteral("binaryStartOffsetA"));
    rightStartEdit_->setObjectName(QStringLiteral("binaryStartOffsetB"));
    compareLengthEdit_->setObjectName(QStringLiteral("binaryCompareLength"));
    lineBytesEdit_->setObjectName(QStringLiteral("binaryLineBytes"));
    blockSizeEdit_->setObjectName(QStringLiteral("binaryBlockSizeMb"));
    maxDiffEdit_->setObjectName(QStringLiteral("maxDifferences"));
    showAllDiffCheck_->setObjectName(QStringLiteral("showAllDifferences"));
    stopAtMaxCheck_->setObjectName(QStringLiteral("stopAtMaxDifferences"));
    showAsciiCheck_->setObjectName(QStringLiteral("binaryShowAscii"));

    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    progressBar_->setTextVisible(true);
    progressBar_->setMinimumHeight(22);
    progressBar_->setMinimumWidth(160);
    progressBar_->setMaximumWidth(240);
    progressBar_->setFormat(text("进度 0% · 等待比较"));
    progressBar_->setObjectName(QStringLiteral("binaryProgressBar"));
    comparedLabel_->setObjectName(QStringLiteral("binaryComparedLabel"));
    speedLabel_->setObjectName(QStringLiteral("binarySpeedLabel"));
    diffCountLabel_->setObjectName(QStringLiteral("binaryDiffCountLabel"));
    elapsedLabel_->setObjectName(QStringLiteral("binaryElapsedLabel"));
    statusLabel_->setObjectName(QStringLiteral("binaryStatusLabel"));
    statusLabel_->setProperty("statusRole", true);
    cancelButton_->setFixedHeight(22);
    startButton_->setObjectName(QStringLiteral("primaryButton"));
    cancelButton_->setObjectName(QStringLiteral("cancelButton"));
    cancelButton_->setProperty("dangerAction", true);
    binaryStatus->addProgressAction(cancelButton_);

    buildMenus(menus);

    QFrame* pathFrame = new QFrame(this);
    pathFrame->setObjectName(QStringLiteral("pathFrame"));
    pathFrame->setProperty("sessionSection", QStringLiteral("pathBar"));
    pathFrame->setFixedHeight(34);
    auto* pathLayout = new QHBoxLayout(pathFrame);
    pathLayout->setContentsMargins(4, 2, 4, 2);
    pathLayout->setSpacing(8);

    leftPathPane_ = new QFrame(this);
    leftPathPane_->setObjectName(QStringLiteral("leftPathPane"));
    leftPathPane_->setProperty("binaryInputSide", static_cast<int>(bincompare::BinaryInputSide::Left));
    auto* leftPathLayout = new QHBoxLayout(leftPathPane_);
    leftPathLayout->setContentsMargins(4, 0, 4, 0);
    auto* leftBadge = new QLabel(QStringLiteral("A"), this);
    leftBadge->setObjectName(QStringLiteral("sideBadge"));
    leftBadge->setBuddy(leftFileEdit_);
    leftFileEdit_->setObjectName(QStringLiteral("binaryLeftPath"));
    leftFileButton_->setObjectName(QStringLiteral("binaryLeftBrowse"));
    leftFileEdit_->setFixedHeight(24);
    workflowux::configurePathField(leftBadge, leftFileEdit_, leftFileButton_,
                                   text("左侧二进制文件路径"));
    leftPathLayout->addWidget(leftBadge);
    leftPathLayout->addWidget(leftFileEdit_, 1);
    leftPathLayout->addWidget(leftFileButton_);

    rightPathPane_ = new QFrame(this);
    rightPathPane_->setObjectName(QStringLiteral("rightPathPane"));
    rightPathPane_->setProperty("binaryInputSide", static_cast<int>(bincompare::BinaryInputSide::Right));
    auto* rightPathLayout = new QHBoxLayout(rightPathPane_);
    rightPathLayout->setContentsMargins(4, 0, 4, 0);
    auto* rightBadge = new QLabel(QStringLiteral("B"), this);
    rightBadge->setObjectName(QStringLiteral("sideBadge"));
    rightBadge->setBuddy(rightFileEdit_);
    rightFileEdit_->setObjectName(QStringLiteral("binaryRightPath"));
    rightFileButton_->setObjectName(QStringLiteral("binaryRightBrowse"));
    rightFileEdit_->setFixedHeight(24);
    workflowux::configurePathField(rightBadge, rightFileEdit_, rightFileButton_,
                                   text("右侧二进制文件路径"));
    rightPathLayout->addWidget(rightBadge);
    rightPathLayout->addWidget(rightFileEdit_, 1);
    rightPathLayout->addWidget(rightFileButton_);
    pathLayout->addWidget(leftPathPane_, 1);
    pathLayout->addWidget(rightPathPane_, 1);

    QFrame* ruleFrame = new QFrame(this);
    ruleFrame->setObjectName(QStringLiteral("ruleFrame"));
    ruleFrame->setProperty("sessionSection", QStringLiteral("commandBar"));
    auto* ruleLayout = new QVBoxLayout(ruleFrame);
    ruleLayout->setContentsMargins(8, 3, 8, 3);
    ruleLayout->setSpacing(3);

    auto* commandLayout = new ResponsiveCommandBar(QStringLiteral("binaryCommandBar"), this);
    const auto makeBarButton = [this](const QString& objectName,
                                      QAction* action,
                                      bool filterPill = false) {
        auto* btn = new QToolButton(this);
        btn->setObjectName(objectName);
        btn->setDefaultAction(action);
        btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        btn->setIconSize(QSize(15, 15));
        if (filterPill) {
            btn->setProperty("filterPill", true);
        }
        return btn;
    };
    QToolButton* allBtn = makeBarButton(QStringLiteral("binaryAllButton"), allAction_, true);
    QToolButton* diffsBtn = makeBarButton(QStringLiteral("binaryDiffsButton"), differencesOnlyAction_, true);
    QToolButton* nextBtn = makeBarButton(QStringLiteral("binaryNextButton"), nextAction_);
    QToolButton* prevBtn = makeBarButton(QStringLiteral("binaryPrevButton"), previousAction_);
    QToolButton* copyRightBtn = makeBarButton(QStringLiteral("binaryCopyRightButton"), copyLeftToRightAction_);
    QToolButton* copyLeftBtn = makeBarButton(QStringLiteral("binaryCopyLeftButton"), copyRightToLeftAction_);
    QToolButton* rulesBtn = makeBarButton(QStringLiteral("binaryRulesButton"), rulesAction_);
    QToolButton* formatBtn = makeBarButton(QStringLiteral("binaryFormatButton"), formatAction_);
    QToolButton* swapBtn = makeBarButton(QStringLiteral("binarySwapButton"), swapAction_);
    QToolButton* reloadBtn = makeBarButton(QStringLiteral("binaryReloadButton"), reloadAction_);

    parameterToggle_ = new QToolButton(this);
    parameterToggle_->setObjectName(QStringLiteral("parameterToggle"));
    parameterToggle_->setText(text("参数"));
    parameterToggle_->setProperty("sectionToggle", true);
    parameterToggle_->setCheckable(true);
    parameterToggle_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    parameterToggle_->setArrowType(Qt::RightArrow);

    parameterSummary_ = new QLabel(
        text("全文件 · 16 字节/行 · 64 MB · 自动显示差异"), this);
    parameterSummary_->setObjectName(QStringLiteral("parameterSummary"));
    parameterSummary_->setMinimumWidth(0);
    parameterSummary_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    parameterSummary_->setToolTip(parameterSummary_->text());

    commandLayout->addButton(allBtn, ResponsiveCommandBar::Essential, text("全部"));
    commandLayout->addButton(diffsBtn, ResponsiveCommandBar::Essential, text("仅差异"));
    commandLayout->addButton(nextBtn, ResponsiveCommandBar::Essential, text("下一处"));
    commandLayout->addButton(prevBtn, ResponsiveCommandBar::Essential, text("上一处"));
    commandLayout->addButton(copyRightBtn, ResponsiveCommandBar::Secondary, text("复制到右"));
    commandLayout->addButton(copyLeftBtn, ResponsiveCommandBar::Secondary, text("复制到左"));
    commandLayout->addButton(rulesBtn, ResponsiveCommandBar::Secondary, text("规则"));
    commandLayout->addButton(formatBtn, ResponsiveCommandBar::Secondary, text("格式"));
    commandLayout->addButton(parameterToggle_, ResponsiveCommandBar::Essential, text("参数"));
    commandLayout->addButton(swapBtn, ResponsiveCommandBar::Secondary, text("互换"));
    commandLayout->addButton(reloadBtn, ResponsiveCommandBar::Essential, text("重新比较"));
    commandLayout->addAuxiliaryWidget(parameterSummary_, ResponsiveCommandBar::WideOnly);
    startButton_->hide();
    cancelButton_->hide();
    ruleLayout->addWidget(commandLayout);

    QFrame* parameterFrame = new QFrame(this);
    parameterFrame->setObjectName(QStringLiteral("parameterFrame"));
    parameterFrame->setProperty("sessionSection", QStringLiteral("advancedArea"));
    auto* parameterLayout = new QHBoxLayout(parameterFrame);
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
    parameterLayout->addWidget(showAsciiCheck_);

    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    auto* sessionAdvancedLayout = new QVBoxLayout(sessionAdvancedRow);
    sessionAdvancedLayout->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedLayout->setSpacing(0);
    sessionAdvancedLayout->addWidget(parameterFrame);
    ruleLayout->addWidget(sessionAdvancedRow);
    parameterFrame->hide();
    sessionAdvancedRow->hide();
    connect(parameterToggle_, &QToolButton::toggled,
            this, [this, parameterFrame, sessionAdvancedRow](bool expanded) {
        parameterToggle_->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        parameterFrame->setVisible(expanded);
        sessionAdvancedRow->setVisible(expanded);
    });

    const auto updateParameterSummary = [this]() {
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
        parameterSummary_->setText(summary);
        parameterSummary_->setToolTip(summary);
    };
    connect(compareLengthEdit_, &QLineEdit::textChanged, this, updateParameterSummary);
    connect(lineBytesEdit_, &QLineEdit::textChanged, this, updateParameterSummary);
    connect(blockSizeEdit_, &QLineEdit::textChanged, this, updateParameterSummary);
    connect(maxDiffEdit_, &QLineEdit::textChanged, this, updateParameterSummary);
    connect(showAllDiffCheck_, &QCheckBox::toggled, this, updateParameterSummary);
    connect(stopAtMaxCheck_, &QCheckBox::toggled, this, updateParameterSummary);

    leftHexEdit_->setObjectName(QStringLiteral("leftHexView"));
    rightHexEdit_->setObjectName(QStringLiteral("rightHexView"));
    leftHexEdit_->setProperty("binaryInputSide", static_cast<int>(bincompare::BinaryInputSide::Left));
    rightHexEdit_->setProperty("binaryInputSide", static_cast<int>(bincompare::BinaryInputSide::Right));
    leftHexEdit_->setAccessibleName(text("左侧二进制十六进制结果"));
    rightHexEdit_->setAccessibleName(text("右侧二进制十六进制结果"));
    leftHexEdit_->setPeerView(rightHexEdit_);
    rightHexEdit_->setPeerView(leftHexEdit_);
    diffOverview_->setObjectName(QStringLiteral("binaryDifferenceOverview"));

    leftPaneInfoLabel_->setObjectName(QStringLiteral("paneInfoLabel"));
    rightPaneInfoLabel_->setObjectName(QStringLiteral("paneInfoLabel"));
    leftPaneInfoLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    rightPaneInfoLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    leftPaneInfoLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    rightPaneInfoLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    updateBinaryInfo();

    QFrame* legendFrame = new QFrame(this);
    legendFrame->setObjectName(QStringLiteral("legendFrame"));
    legendFrame->setMaximumHeight(22);
    auto* legendLayout = new QHBoxLayout(legendFrame);
    legendLayout->setContentsMargins(8, 1, 8, 1);
    legendLayout->setSpacing(10);
    legendLayout->addWidget(new QLabel(text("<span style='color:#6f7780;'>■</span> 相同"), this));
    legendLayout->addWidget(new QLabel(text("<span style='color:#e25757;'>■</span> 差异"), this));
    legendLayout->addWidget(new QLabel(text("<span style='color:#f2b84b;'>■</span> 当前差异"), this));
    legendLayout->addWidget(new QLabel(text("<span style='color:#7d5bd6;'>◆</span> 书签"), this));
    legendLayout->addStretch(1);
    viewModeLabel_ = new QLabel(text("显示：全部差异"), this);
    viewModeLabel_->setObjectName(QStringLiteral("viewModeLabel"));
    legendLayout->addWidget(viewModeLabel_);

    QWidget* leftPane = new QWidget(this);
    leftPane->setObjectName(QStringLiteral("binaryLeftContentPane"));
    auto* leftLayout = new QVBoxLayout(leftPane);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->addWidget(leftPaneInfoLabel_);
    leftLayout->addWidget(leftHexEdit_, 1);

    QWidget* rightPane = new QWidget(this);
    rightPane->setObjectName(QStringLiteral("binaryRightContentPane"));
    auto* rightLayout = new QVBoxLayout(rightPane);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->addWidget(rightPaneInfoLabel_);
    rightLayout->addWidget(rightHexEdit_, 1);

    auto* hexSplitter = new QSplitter(Qt::Horizontal, this);
    hexSplitter->setObjectName(QStringLiteral("comparisonSplitter"));
    hexSplitter->addWidget(leftPane);
    hexSplitter->addWidget(rightPane);
    hexSplitter->setStretchFactor(0, 1);
    hexSplitter->setStretchFactor(1, 1);

    auto* mainSplitter = new QSplitter(Qt::Horizontal, this);
    mainSplitter->setObjectName(QStringLiteral("binaryMainSplitter"));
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
    auto* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(searchBar_);
    sessionContentLayout->addWidget(mainSplitter, 1);
    sessionContentLayout->addWidget(inspectorBar_);

    auto* sessionHeader = new workflowux::CompareShellHeader(ruleFrame, pathFrame, this);
    sessionHeader->addExtension(legendFrame);
    auto* shell = new workflowux::CompareShell(sessionHeader, sessionContent, binaryStatus, this);
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    rootLayout->setMenuBar(menuBar_);
    rootLayout->addWidget(shell, 1);

    // Wire inputs & controls
    connect(leftFileButton_, &QPushButton::clicked, this, &BinaryComparePage::browseLeftFile);
    connect(rightFileButton_, &QPushButton::clicked, this, &BinaryComparePage::browseRightFile);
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
    connect(leftFileEdit_, &QLineEdit::textChanged, this, &BinaryComparePage::updateBinaryInfo);
    connect(rightFileEdit_, &QLineEdit::textChanged, this, &BinaryComparePage::updateBinaryInfo);
    connect(lineBytesEdit_, &QLineEdit::textChanged, this, [this](const QString& raw) {
        updateBinaryInfo();
        bool ok = false;
        const int val = raw.trimmed().toInt(&ok);
        if (ok && val >= 1 && val <= 256) {
            leftHexEdit_->setLineBytes(val);
            rightHexEdit_->setLineBytes(val);
            if (!restoringState_) {
                saveBytesPerLinePreference(val);
            }
        }
    });
    const auto notifyInputChange = [this]() {
        if (!restoringState_) {
            emit inputsChanged();
        }
    };
    for (QLineEdit* edit : {leftFileEdit_, rightFileEdit_, leftStartEdit_, rightStartEdit_,
                            compareLengthEdit_, lineBytesEdit_, blockSizeEdit_, maxDiffEdit_}) {
        connect(edit, &QLineEdit::textChanged, this, notifyInputChange);
        connect(edit, &QLineEdit::editingFinished, this, [this]() {
            if (!restoringState_) emit autoSessionRequested();
        });
    }
    for (QCheckBox* box : {showAllDiffCheck_, stopAtMaxCheck_}) {
        connect(box, &QCheckBox::toggled, this, notifyInputChange);
        connect(box, &QCheckBox::toggled, this, [this]() {
            if (!restoringState_) emit autoSessionRequested();
        });
    }
    connect(showAsciiCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        if (showAsciiAction_ && showAsciiAction_->isChecked() != checked) {
            const QSignalBlocker b(showAsciiAction_);
            showAsciiAction_->setChecked(checked);
        }
        leftHexEdit_->setShowAsciiColumn(checked);
        rightHexEdit_->setShowAsciiColumn(checked);
        if (!restoringState_) {
            saveShowAsciiPreference(checked);
        }
    });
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
    connect(startButton_, &QPushButton::clicked, startAction_, &QAction::trigger);
    connect(cancelButton_, &QPushButton::clicked, cancelAction_, &QAction::trigger);
    connect(showAllDiffCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        maxDiffEdit_->setEnabled(!checked && !busy());
        stopAtMaxCheck_->setEnabled(!checked && !busy());
    });

    recompareTimer_->setSingleShot(true);
    recompareTimer_->setInterval(kBinaryRecompareMs);
    connect(recompareTimer_, &QTimer::timeout, this, &BinaryComparePage::startRecompare);

    connect(diffOverview_, &DiffOverviewWidget::differenceActivated,
            this, &BinaryComparePage::showDifference);
    connect(diffOverview_, &DiffOverviewWidget::logicalOffsetActivated,
            this, [this](quint64 logicalOffset) {
        synchronizingScroll_ = true;
        leftHexEdit_->setFirstOffset(logicalOffset);
        if (leftHexEdit_->hasAlignmentGaps()) {
            rightHexEdit_->setFirstVisualLine(leftHexEdit_->firstVisualLine());
        } else {
            rightHexEdit_->setFirstOffset(mapAtoB(logicalOffset));
        }
        synchronizingScroll_ = false;
        diffOverview_->setViewport(leftHexEdit_->firstOffset(),
                                   leftHexEdit_->visibleByteCount());
        currentLogicalOffset_ = leftHexEdit_->firstOffset();
        hasCurrentLogicalOffset_ = true;
    });

    connect(searchBar_, &HexSearchBar::findRequested, this, [this](bool backwards) {
        beginSearch(false, backwards);
    });
    connect(searchBar_, &HexSearchBar::replaceCurrentRequested,
            this, &BinaryComparePage::replaceSearchResult);
    connect(searchBar_, &HexSearchBar::replaceAllRequested,
            this, &BinaryComparePage::replaceAllSearch);
    connect(searchBar_, &HexSearchBar::closed, this, [this]() {
        if (HexViewWidget* v = activeHexView()) {
            v->setFocus(Qt::OtherFocusReason);
        }
    });

    wireHexViews();
    loadHexPreferences();
    updateParameterSummary();
    applyPreferences();
    workflowux::setTabSequence({leftFileEdit_, leftFileButton_, rightFileEdit_,
                                rightFileButton_, parameterToggle_,
                                leftHexEdit_, rightHexEdit_});
    compareTaskHost_ = new comparetask::AsyncTaskHost(this);
    searchTaskHost_ = new comparetask::AsyncTaskHost(this);
    replaceTaskHost_ = new comparetask::AsyncTaskHost(this);
    setRunning(false);
}

BinaryComparePage::~BinaryComparePage()
{
    recompareTimer_->stop();
    disconnect(leftHexEdit_, 0, this, 0);
    disconnect(rightHexEdit_, 0, this, 0);
    if (compareTaskHost_) compareTaskHost_->cancelAndWait();
    delete recompareTempDir_;
    recompareTempDir_ = nullptr;
    if (searchTaskHost_) searchTaskHost_->cancelAndWait();
    if (replaceTaskHost_) replaceTaskHost_->cancelAndWait();
}

void BinaryComparePage::buildMenus(const workflowux::AppMenus& menus)
{
    openLeftAction_ = new QAction(text("打开左侧"), this);
    openRightAction_ = new QAction(text("打开右侧"), this);
    startAction_ = new QAction(text("重新比较"), this);
    cancelAction_ = new QAction(text("取消"), this);
    reloadAction_ = new QAction(text("重新比较"), this);
    nextAction_ = new QAction(text("下一处"), this);
    previousAction_ = new QAction(text("上一处"), this);
    allAction_ = new QAction(text("全部"), this);
    differencesOnlyAction_ = new QAction(text("仅显示差异"), this);
    rulesAction_ = new QAction(text("规则"), this);
    formatAction_ = new QAction(text("格式"), this);
    swapAction_ = new QAction(text("左右互换"), this);
    copyLeftToRightAction_ = new QAction(text("复制到右侧 (L→R)"), this);
    copyRightToLeftAction_ = new QAction(text("复制到左侧 (R→L)"), this);
    showAsciiAction_ = new QAction(text("显示 ASCII 列"), this);
    jumpAction_ = new QAction(text("跳转到偏移"), this);
    viewReportAction_ = new QAction(text("查看差异报告"), this);
    exportAction_ = new QAction(text("导出差异报告"), this);
    findAction_ = new QAction(text("查找字节/文本"), this);
    findNextAction_ = new QAction(text("查找下一个"), this);
    findPreviousAction_ = new QAction(text("查找上一个"), this);
    replaceAction_ = new QAction(text("替换当前匹配"), this);
    replaceAllAction_ = new QAction(text("全部替换当前搜索"), this);
    toggleBookmarkAction_ = new QAction(text("切换书签"), this);
    previousBookmarkAction_ = new QAction(text("上一个书签"), this);
    nextBookmarkAction_ = new QAction(text("下一个书签"), this);
    clearBookmarksAction_ = new QAction(text("清空书签"), this);
    saveLeftEditsAction_ = new QAction(text("保存左侧字节修改"), this);
    saveRightEditsAction_ = new QAction(text("保存右侧字节修改"), this);
    insertByteAction_ = new QAction(text("插入 00 字节"), this);
    deleteByteAction_ = new QAction(text("删除当前字节"), this);
    undoEditAction_ = new QAction(text("撤销字节修改"), this);
    redoEditAction_ = new QAction(text("重做字节修改"), this);

    const auto describeAction = [](QAction* action, const QString& objectName,
                                   const QString& description) {
        action->setObjectName(objectName);
        action->setToolTip(description);
        action->setStatusTip(description);
        action->setWhatsThis(description);
    };
    describeAction(openLeftAction_, QStringLiteral("binaryOpenLeftAction"),
                   text("打开或替换左侧文件。"));
    describeAction(openRightAction_, QStringLiteral("binaryOpenRightAction"),
                   text("打开或替换右侧文件。"));
    describeAction(startAction_, QStringLiteral("binaryStartAction"),
                   text("按当前路径和规则重新比较；选择两个文件后会自动比较，也可按 F5。"));
    describeAction(cancelAction_, QStringLiteral("binaryCancelAction"),
                   text("取消正在运行的后台比较；空闲时不会关闭窗口。"));
    describeAction(previousAction_, QStringLiteral("binaryPreviousDifferenceAction"),
                   text("定位到上一处已保留差异；也可按 F7。"));
    describeAction(nextAction_, QStringLiteral("binaryNextDifferenceAction"),
                   text("定位到下一处已保留差异；也可按 F8。"));
    describeAction(reloadAction_, QStringLiteral("binaryRecompareAction"),
                   text("重新比较当前左右文件；也可按 F5。"));
    describeAction(allAction_, QStringLiteral("binaryAllAction"),
                   text("显示全部已保留的二进制比较内容。"));
    describeAction(differencesOnlyAction_, QStringLiteral("differencesOnlyAction"),
                   text("只显示当前保留的差异区域。"));
    describeAction(rulesAction_, QStringLiteral("binaryRulesAction"),
                   text("规则仅包括比较范围、读取块和差异保留策略；不提供内容转换或完整文件格式表达式。"));
    describeAction(formatAction_, QStringLiteral("binaryFormatAction"),
                   text("设置每行显示 1–256 字节；不改变文件内容或比较语义。"));
    describeAction(swapAction_, QStringLiteral("binarySwapAction"),
                   text("互换左右文件及起始偏移。"));
    describeAction(copyLeftToRightAction_, QStringLiteral("binaryCopyLeftToRightAction"),
                   text("将左侧选区或当前差异块复制到右侧（支持 Ctrl+Z 撤销）。"));
    describeAction(copyRightToLeftAction_, QStringLiteral("binaryCopyRightToLeftAction"),
                   text("将右侧选区或当前差异块复制到左侧（支持 Ctrl+Z 撤销）。"));
    describeAction(viewReportAction_, QStringLiteral("viewReportAction"),
                   text("查看当前二进制比较报告。"));
    describeAction(exportAction_, QStringLiteral("binaryExportAction"),
                   text("导出范围：当前已保留的二进制差异及完整性状态"));
    replaceAction_->setObjectName(QStringLiteral("replaceAction"));
    replaceAllAction_->setObjectName(QStringLiteral("replaceAllAction"));
    saveLeftEditsAction_->setObjectName(QStringLiteral("saveLeftEditsAction"));
    saveRightEditsAction_->setObjectName(QStringLiteral("saveRightEditsAction"));
    insertByteAction_->setObjectName(QStringLiteral("insertByteAction"));
    deleteByteAction_->setObjectName(QStringLiteral("deleteByteAction"));
    undoEditAction_->setObjectName(QStringLiteral("undoEditAction"));
    redoEditAction_->setObjectName(QStringLiteral("redoEditAction"));

    workflowux::bindCustomShortcut(startAction_, QStringLiteral("recompare"), QKeySequence(Qt::Key_F5));
    workflowux::bindCustomShortcut(cancelAction_, QStringLiteral("cancelTask"), QKeySequence(Qt::Key_Escape));
    workflowux::bindCustomShortcut(previousAction_, QStringLiteral("prevDiff"), QKeySequence(Qt::Key_F7));
    workflowux::bindCustomShortcut(nextAction_, QStringLiteral("nextDiff"), QKeySequence(Qt::Key_F8));
    workflowux::bindCustomShortcut(jumpAction_, QStringLiteral("goToLine"), QKeySequence(QStringLiteral("Ctrl+G")));
    workflowux::bindCustomShortcut(findAction_, QStringLiteral("find"), QKeySequence(QStringLiteral("Ctrl+F")));
    workflowux::bindCustomShortcut(replaceAction_, QStringLiteral("replace"), QKeySequence(QStringLiteral("Ctrl+H")));
    workflowux::bindCustomShortcut(copyLeftToRightAction_, QStringLiteral("copyRight"), QKeySequence(QStringLiteral("Ctrl+Alt+Right")));
    workflowux::bindCustomShortcut(copyRightToLeftAction_, QStringLiteral("copyLeft"), QKeySequence(QStringLiteral("Ctrl+Alt+Left")));
    swapAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+S")));
    viewReportAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+P")));
    exportAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+E")));
    findNextAction_->setShortcut(QKeySequence(Qt::Key_F3));
    findPreviousAction_->setShortcut(QKeySequence(QStringLiteral("Shift+F3")));
    replaceAllAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+H")));
    toggleBookmarkAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+B")));
    previousBookmarkAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Up")));
    nextBookmarkAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Down")));
    differencesOnlyAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    insertByteAction_->setShortcut(QKeySequence(Qt::Key_Insert));
    deleteByteAction_->setShortcut(QKeySequence(Qt::Key_Delete));
    undoEditAction_->setShortcut(QKeySequence::Undo);
    redoEditAction_->setShortcut(QKeySequence::Redo);

    allAction_->setCheckable(true);
    allAction_->setChecked(true);
    differencesOnlyAction_->setCheckable(true);
    differencesOnlyAction_->setEnabled(false);
    showAsciiAction_->setCheckable(true);
    showAsciiAction_->setChecked(true);

    openLeftAction_->setIcon(apptheme::icon(apptheme::IconId::Open));
    openRightAction_->setIcon(apptheme::icon(apptheme::IconId::Open));
    startAction_->setIcon(apptheme::icon(apptheme::IconId::Play));
    cancelAction_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    previousAction_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    nextAction_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    reloadAction_->setIcon(apptheme::icon(apptheme::IconId::Reload));
    allAction_->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    differencesOnlyAction_->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    rulesAction_->setIcon(apptheme::icon(apptheme::IconId::Rules));
    formatAction_->setIcon(apptheme::icon(apptheme::IconId::Format));
    swapAction_->setIcon(apptheme::icon(apptheme::IconId::Swap));
    copyLeftToRightAction_->setIcon(apptheme::icon(apptheme::IconId::CopyRight));
    copyRightToLeftAction_->setIcon(apptheme::icon(apptheme::IconId::CopyLeft));

    for (QAction* hexAction : {insertByteAction_, deleteByteAction_, undoEditAction_, redoEditAction_}) {
        hexAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        leftHexEdit_->addAction(hexAction);
        rightHexEdit_->addAction(hexAction);
    }

    const QList<QAction*> pageActions = {
        startAction_, cancelAction_, previousAction_, nextAction_, reloadAction_,
        swapAction_, copyLeftToRightAction_, copyRightToLeftAction_, jumpAction_,
        viewReportAction_, exportAction_, findAction_, findNextAction_, findPreviousAction_,
        replaceAction_, replaceAllAction_, toggleBookmarkAction_, previousBookmarkAction_,
        nextBookmarkAction_, clearBookmarksAction_, differencesOnlyAction_
    };
    for (QAction* act : pageActions) {
        act->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        addAction(act);
    }

    connect(startAction_, &QAction::changed, startButton_, [this]() {
        startButton_->setEnabled(startAction_->isEnabled());
    });
    connect(cancelAction_, &QAction::changed, cancelButton_, [this]() {
        cancelButton_->setEnabled(cancelAction_->isEnabled());
    });
    connect(startAction_, &QAction::enabledChanged, reloadAction_, &QAction::setEnabled);

    connect(openLeftAction_, &QAction::triggered, this, &BinaryComparePage::browseLeftFile);
    connect(openRightAction_, &QAction::triggered, this, &BinaryComparePage::browseRightFile);
    connect(startAction_, &QAction::triggered, this, &BinaryComparePage::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &BinaryComparePage::cancelTask);
    connect(reloadAction_, &QAction::triggered, this, &BinaryComparePage::startCompare);
    connect(swapAction_, &QAction::triggered, this, &BinaryComparePage::swapSides);
    connect(copyLeftToRightAction_, &QAction::triggered, this, &BinaryComparePage::copyLeftToRight);
    connect(copyRightToLeftAction_, &QAction::triggered, this, &BinaryComparePage::copyRightToLeft);
    connect(jumpAction_, &QAction::triggered, this, &BinaryComparePage::jumpToOffset);
    connect(viewReportAction_, &QAction::triggered, this, &BinaryComparePage::showReport);
    connect(exportAction_, &QAction::triggered, this, &BinaryComparePage::exportReport);
    connect(findAction_, &QAction::triggered, this, [this]() { openFindBar(false); });
    connect(findNextAction_, &QAction::triggered, this, &BinaryComparePage::findNext);
    connect(findPreviousAction_, &QAction::triggered, this, &BinaryComparePage::findPrevious);
    connect(replaceAction_, &QAction::triggered, this, [this]() {
        if (!searchBar_->isVisible() || !searchBar_->isReplaceVisible()) {
            openFindBar(true);
        } else {
            replaceSearchResult();
        }
    });
    connect(replaceAllAction_, &QAction::triggered, this, &BinaryComparePage::replaceAllSearch);
    connect(toggleBookmarkAction_, &QAction::triggered, this, &BinaryComparePage::toggleBookmark);
    connect(previousBookmarkAction_, &QAction::triggered, this, &BinaryComparePage::previousBookmark);
    connect(nextBookmarkAction_, &QAction::triggered, this, &BinaryComparePage::nextBookmark);
    connect(clearBookmarksAction_, &QAction::triggered, this, &BinaryComparePage::clearBookmarks);
    connect(saveLeftEditsAction_, &QAction::triggered, this, &BinaryComparePage::saveLeftEdits);
    connect(saveRightEditsAction_, &QAction::triggered, this, &BinaryComparePage::saveRightEdits);
    connect(insertByteAction_, &QAction::triggered, this, &BinaryComparePage::insertSelectedByte);
    connect(deleteByteAction_, &QAction::triggered, this, &BinaryComparePage::deleteSelectedByte);
    connect(undoEditAction_, &QAction::triggered, this, &BinaryComparePage::undoActiveEdit);
    connect(redoEditAction_, &QAction::triggered, this, &BinaryComparePage::redoActiveEdit);
    connect(allAction_, &QAction::triggered, this, [this]() {
        differencesOnlyAction_->setChecked(false);
    });
    connect(differencesOnlyAction_, &QAction::toggled, this, [this](bool checked) {
        allAction_->setChecked(!checked);
        leftHexEdit_->setDifferencesOnly(checked);
        rightHexEdit_->setDifferencesOnly(checked);
        if (viewModeLabel_) {
            viewModeLabel_->setText(checked ? text("显示：仅差异") : text("显示：全部内容"));
        }
        diffOverview_->setViewport(leftHexEdit_->firstOffset(),
                                   leftHexEdit_->visibleByteCount());
    });
    connect(showAsciiAction_, &QAction::toggled, this, [this](bool checked) {
        if (showAsciiCheck_->isChecked() != checked) {
            showAsciiCheck_->setChecked(checked);
        }
    });
    connect(rulesAction_, &QAction::triggered, this, [this]() {
        parameterToggle_->setChecked(true);
        leftStartEdit_->setFocus();
        leftStartEdit_->selectAll();
        statusLabel_->setText(text("Binary 规则仅包括起始偏移、比较长度、读取块和差异保留策略；当前不提供内容转换或完整文件格式表达式。"));
    });
    connect(formatAction_, &QAction::triggered, this, [this]() {
        parameterToggle_->setChecked(true);
        lineBytesEdit_->setFocus();
        lineBytesEdit_->selectAll();
        statusLabel_->setText(text("Binary 格式仅控制每行显示 1–256 字节；改变行宽不会修改文件内容、比较范围或差异语义。"));
    });
    connect(nextAction_, &QAction::triggered, this, [this]() {
        const int index = diffOverview_->selectedIndex() + 1;
        if (index >= 0 && index < diffOverview_->differenceCount()) {
            showDifference(index);
        }
    });
    connect(previousAction_, &QAction::triggered, this, [this]() {
        const int index = diffOverview_->selectedIndex() - 1;
        if (index >= 0 && index < diffOverview_->differenceCount()) {
            showDifference(index);
        }
    });

    menuBar_ = new QMenuBar(this);
    menuBar_->setObjectName(QStringLiteral("sessionMenuBar"));
    QMenu* sessionMenu = menuBar_->addMenu(text("会话(S)"));
    for (QAction* act : menus.session) {
        if (act) sessionMenu->addAction(act);
    }
    if (!menus.session.isEmpty()) sessionMenu->addSeparator();
    sessionMenu->addAction(startAction_);

    QMenu* fileMenu = menuBar_->addMenu(text("文件(F)"));
    fileMenu->addAction(openLeftAction_);
    fileMenu->addAction(openRightAction_);
    fileMenu->addSeparator();
    fileMenu->addAction(exportAction_);
    fileMenu->addAction(saveLeftEditsAction_);
    fileMenu->addAction(saveRightEditsAction_);
    fileMenu->addSeparator();
    fileMenu->addAction(reloadAction_);

    QMenu* editMenu = menuBar_->addMenu(text("编辑(E)"));
    editMenu->addAction(undoEditAction_);
    editMenu->addAction(redoEditAction_);
    editMenu->addSeparator();
    editMenu->addAction(copyLeftToRightAction_);
    editMenu->addAction(copyRightToLeftAction_);
    editMenu->addSeparator();
    editMenu->addAction(insertByteAction_);
    editMenu->addAction(deleteByteAction_);

    QMenu* searchMenu = menuBar_->addMenu(text("搜索(R)"));
    searchMenu->addAction(nextAction_);
    searchMenu->addAction(previousAction_);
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

    QMenu* viewMenu = menuBar_->addMenu(text("视图(V)"));
    viewMenu->addAction(differencesOnlyAction_);
    viewMenu->addAction(showAsciiAction_);
    viewMenu->addAction(viewReportAction_);

    QMenu* toolsMenu = menuBar_->addMenu(text("工具(T)"));
    toolsMenu->addAction(swapAction_);
    if (menus.settings) {
        toolsMenu->addSeparator();
        toolsMenu->addAction(menus.settings);
    }

    if (!menus.help.isEmpty()) {
        QMenu* helpMenu = menuBar_->addMenu(text("帮助(H)"));
        for (QAction* act : menus.help) {
            if (act) helpMenu->addAction(act);
        }
    }
    menuBar_->hide();
    menuBar_->setMaximumHeight(0);
}

void BinaryComparePage::wireHexViews()
{
    auto zoomPair = [this](int delta) {
        if (delta == 0) {
            hexFontSizeOverride_ = 0;
            saveHexFontSizePreference(0);
            applyHexFont();
            return;
        }
        const int cur = leftHexEdit_->font().pointSize() > 0
            ? leftHexEdit_->font().pointSize()
            : apptheme::monoFontSize();
        const int nextSize = qBound(8, cur + delta, 24);
        hexFontSizeOverride_ = nextSize;
        saveHexFontSizePreference(nextSize);
        applyHexFont();
    };
    connect(leftHexEdit_, &HexViewWidget::fontZoomRequested, this, zoomPair);
    connect(rightHexEdit_, &HexViewWidget::fontZoomRequested, this, zoomPair);

    connect(leftHexEdit_, &HexViewWidget::contentsEdited, this, [this]() {
        binaryContentEdited();
        inspectorBar_->updateFromView(leftHexEdit_, false);
    });
    connect(rightHexEdit_, &HexViewWidget::contentsEdited, this, [this]() {
        binaryContentEdited();
        inspectorBar_->updateFromView(rightHexEdit_, true);
    });
    connect(leftHexEdit_, &HexViewWidget::copyToOtherRequested,
            this, &BinaryComparePage::copyLeftToRight);
    connect(rightHexEdit_, &HexViewWidget::copyToOtherRequested,
            this, &BinaryComparePage::copyRightToLeft);

    const auto syncEditActions = [this]() {
        const bool isRunning = busy();
        saveLeftEditsAction_->setEnabled(!isRunning && leftHexEdit_->hasEdits());
        saveRightEditsAction_->setEnabled(!isRunning && rightHexEdit_->hasEdits());
        undoEditAction_->setEnabled(!isRunning
                                    && (leftHexEdit_->canUndoEdit() || rightHexEdit_->canUndoEdit()));
        redoEditAction_->setEnabled(!isRunning
                                    && (leftHexEdit_->canRedoEdit() || rightHexEdit_->canRedoEdit()));
        emit dirtyChanged(hasUnsavedEdits());
    };
    connect(leftHexEdit_, &HexViewWidget::editStateChanged, this, [syncEditActions](bool) {
        syncEditActions();
    });
    connect(rightHexEdit_, &HexViewWidget::editStateChanged, this, [syncEditActions](bool) {
        syncEditActions();
    });

    connect(leftHexEdit_, &HexViewWidget::firstOffsetChanged, this, [this](quint64 logicalOffset) {
        if (synchronizingScroll_) return;
        synchronizingScroll_ = true;
        if (leftHexEdit_->hasAlignmentGaps()) {
            rightHexEdit_->setFirstVisualLine(leftHexEdit_->firstVisualLine());
        } else {
            rightHexEdit_->setFirstOffset(mapAtoB(logicalOffset));
        }
        synchronizingScroll_ = false;
        diffOverview_->setViewport(logicalOffset, leftHexEdit_->visibleByteCount());
        currentLogicalOffset_ = logicalOffset;
        hasCurrentLogicalOffset_ = true;
        toggleBookmarkAction_->setEnabled(!busy());
    });
    connect(rightHexEdit_, &HexViewWidget::firstOffsetChanged, this, [this](quint64 logicalOffset) {
        if (synchronizingScroll_) return;
        const quint64 leftLogicalOffset = mapBtoA(logicalOffset);
        synchronizingScroll_ = true;
        if (rightHexEdit_->hasAlignmentGaps()) {
            leftHexEdit_->setFirstVisualLine(rightHexEdit_->firstVisualLine());
        } else {
            leftHexEdit_->setFirstOffset(leftLogicalOffset);
        }
        synchronizingScroll_ = false;
        diffOverview_->setViewport(leftHexEdit_->firstOffset(), rightHexEdit_->visibleByteCount());
        currentLogicalOffset_ = leftHexEdit_->firstOffset();
        hasCurrentLogicalOffset_ = true;
        toggleBookmarkAction_->setEnabled(!busy());
    });
    connect(leftHexEdit_, &HexViewWidget::selectionChanged, this, [this](quint64, quint64) {
        inspectorBar_->updateFromView(leftHexEdit_, false);
    });
    connect(rightHexEdit_, &HexViewWidget::selectionChanged, this, [this](quint64, quint64) {
        inspectorBar_->updateFromView(rightHexEdit_, true);
    });
}

void BinaryComparePage::loadHexPreferences()
{
    const QSettings settings = binaryPrefSettings();
    const int savedFont = settings.value(QStringLiteral("binary/hexFontSize"), 0).toInt();
    hexFontSizeOverride_ = (savedFont >= 8 && savedFont <= 24) ? savedFont : 0;

    const int savedBpl = settings.value(QStringLiteral("binary/bytesPerLine"), 16).toInt();
    const int bpl = (savedBpl >= 1 && savedBpl <= 256) ? savedBpl : 16;
    const bool showAscii = settings.value(QStringLiteral("binary/showAsciiColumn"), true).toBool();

    restoringState_ = true;
    lineBytesEdit_->setText(QString::number(bpl));
    showAsciiCheck_->setChecked(showAscii);
    if (showAsciiAction_) {
        showAsciiAction_->setChecked(showAscii);
    }
    leftHexEdit_->setLineBytes(bpl);
    rightHexEdit_->setLineBytes(bpl);
    leftHexEdit_->setShowAsciiColumn(showAscii);
    rightHexEdit_->setShowAsciiColumn(showAscii);
    restoringState_ = false;
    applyHexFont();
}

void BinaryComparePage::saveHexFontSizePreference(int pointSize)
{
    QSettings settings = binaryPrefSettings();
    if (pointSize >= 8 && pointSize <= 24) {
        settings.setValue(QStringLiteral("binary/hexFontSize"), pointSize);
    } else {
        settings.remove(QStringLiteral("binary/hexFontSize"));
    }
}

void BinaryComparePage::saveBytesPerLinePreference(int bytesPerLine)
{
    if (bytesPerLine >= 1 && bytesPerLine <= 256) {
        QSettings settings = binaryPrefSettings();
        settings.setValue(QStringLiteral("binary/bytesPerLine"), bytesPerLine);
    }
}

void BinaryComparePage::saveShowAsciiPreference(bool visible)
{
    QSettings settings = binaryPrefSettings();
    settings.setValue(QStringLiteral("binary/showAsciiColumn"), visible);
}

void BinaryComparePage::applyHexFont()
{
    const QFont f = hexFontSizeOverride_ >= 8
        ? apptheme::monoFont(hexFontSizeOverride_)
        : apptheme::monoFont();
    leftHexEdit_->setFont(f);
    rightHexEdit_->setFont(f);
    leftHexEdit_->viewport()->update();
    rightHexEdit_->viewport()->update();
}

void BinaryComparePage::applyPreferences()
{
    const bool dark = apptheme::isDark();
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

    applyHexFont();
    inspectorBar_->applyPreferences();
    workflowux::refreshCustomShortcuts(this);
}

bool BinaryComparePage::busy() const
{
    return (compareTaskHost_ && compareTaskHost_->isRunning())
        || (searchTaskHost_ && searchTaskHost_->isRunning())
        || (replaceTaskHost_ && replaceTaskHost_->isRunning());
}

bool BinaryComparePage::hasUnsavedEdits() const
{
    return (leftHexEdit_ && leftHexEdit_->hasEdits())
        || (rightHexEdit_ && rightHexEdit_->hasEdits());
}

bool BinaryComparePage::saveAllEdits()
{
    if (leftHexEdit_->hasEdits()) {
        saveLeftEdits();
    }
    if (rightHexEdit_->hasEdits()) {
        saveRightEdits();
    }
    return !hasUnsavedEdits();
}

void BinaryComparePage::discardEdits()
{
    recompareTimer_->stop();
    leftHexEdit_->clearView();
    rightHexEdit_->clearView();
    emit dirtyChanged(false);
}

bool BinaryComparePage::resolveUnsavedChanges()
{
    if (!hasUnsavedEdits()) {
        return true;
    }
    QMessageBox box(QMessageBox::Question,
                    text("保存字节修改"),
                    text("当前二进制会话包含未保存的字节修改，是否先保存？"),
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                    this);
    box.setDefaultButton(QMessageBox::Cancel);
    if (auto* btn = box.button(QMessageBox::Save)) btn->setText(text("保存"));
    if (auto* btn = box.button(QMessageBox::Discard)) btn->setText(text("放弃"));
    if (auto* btn = box.button(QMessageBox::Cancel)) btn->setText(text("取消"));
    const int chosen = box.exec();
    if (chosen == QMessageBox::Cancel) {
        return false;
    }
    if (chosen == QMessageBox::Save) {
        return saveAllEdits();
    }
    discardEdits();
    return true;
}

bool BinaryComparePage::canRecompare() const
{
    return !busy();
}

void BinaryComparePage::recompare()
{
    startCompare();
}

void BinaryComparePage::openPair(const QString& leftPath,
                                 const QString& rightPath,
                                 bool autoCompare)
{
    if (busy()) return;
    leftFileEdit_->setText(leftPath);
    rightFileEdit_->setText(rightPath);
    leftStartEdit_->setText(QStringLiteral("0"));
    rightStartEdit_->setText(QStringLiteral("0"));
    compareLengthEdit_->setText(QStringLiteral("0"));
    bookmarks_.clear();
    diffOverview_->clearBookmarks();
    restoreBookmarks_ = false;
    refreshBinary(autoCompare);
}

void BinaryComparePage::previewSingleSide(bool rightSide, const QString& path)
{
    if (busy()) return;
    leftFileEdit_->setText(rightSide ? QString() : path);
    rightFileEdit_->setText(rightSide ? path : QString());
    leftStartEdit_->setText(QStringLiteral("0"));
    rightStartEdit_->setText(QStringLiteral("0"));
    compareLengthEdit_->setText(QStringLiteral("0"));
    differences_.clear();
    diffOverview_->clearDifferences();
    bookmarks_.clear();
    diffOverview_->clearBookmarks();
    restoreBookmarks_ = false;
    if (rightSide) {
        leftHexEdit_->clearView();
        rightHexEdit_->setFiles(path, QString(), 0, 0, 0);
    } else {
        leftHexEdit_->setFiles(path, QString(), 0, 0, 0);
        rightHexEdit_->clearView();
    }
    setRunning(false);
}

void BinaryComparePage::openAtOffsets(const QString& leftPath,
                                      const QString& rightPath,
                                      quint64 offsetA,
                                      quint64 offsetB)
{
    if (busy()) return;
    leftFileEdit_->setText(leftPath);
    rightFileEdit_->setText(rightPath);
    leftStartEdit_->setText(QString::number(offsetA));
    rightStartEdit_->setText(QString::number(offsetB));
    compareLengthEdit_->setText(QStringLiteral("0"));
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
                              .arg(formatHexOffset(offsetA), formatHexOffset(offsetB)));
    setRunning(false);
    emit autoSessionRequested();
}

bool BinaryComparePage::applyCompareSession(const bincompare::CompareSession& session,
                                            const QString& statusText)
{
    if (busy() || hasUnsavedEdits()) {
        QMessageBox::warning(this,
                             text("无法载入会话"),
                             text("请先结束当前二进制任务并保存或放弃字节修改。"));
        return false;
    }
    restoringState_ = true;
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
    restoringState_ = false;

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
    if (!statusText.isEmpty()) {
        statusLabel_->setText(statusText);
    }
    setRunning(false);
    emit autoSessionRequested();
    return true;
}

bool BinaryComparePage::currentCompareSession(bincompare::CompareSession* session) const
{
    if (!session) return false;
    bincompare::CompareOptions options;
    QString error;
    if (!buildCompareOptions(&options, &error)) return false;

    const QString lPath = leftFileEdit_->text().trimmed();
    const QString rPath = rightFileEdit_->text().trimmed();
    if (lPath.isEmpty() || rPath.isEmpty()) return false;

    quint64 maxDiffs = 0;
    if (!parseU64(maxDiffEdit_, text("最大差异段"), &maxDiffs, &error) || maxDiffs == 0) {
        return false;
    }

    bincompare::CompareSession current;
    current.leftPath = lPath;
    current.rightPath = rPath;
    current.startOffsetA = options.startOffsetA;
    current.startOffsetB = options.startOffsetB;
    current.compareLength = options.compareLength;
    current.lineBytes = lineBytesEdit_->text().trimmed().toInt();
    current.blockSizeMb = blockSizeEdit_->text().trimmed().toInt();
    current.maxDifferences = maxDiffs;
    current.showAllDifferences = showAllDiffCheck_->isChecked();
    current.stopAtMaxDifferences = stopAtMaxCheck_->isChecked();
    current.bookmarks = bookmarks_;
    *session = current;
    return true;
}

QJsonObject BinaryComparePage::sessionState() const
{
    QJsonObject state;
    state.insert(QStringLiteral("binaryLeftPath"), leftFileEdit_->text());
    state.insert(QStringLiteral("binaryRightPath"), rightFileEdit_->text());
    state.insert(QStringLiteral("binaryStartOffsetA"), leftStartEdit_->text());
    state.insert(QStringLiteral("binaryStartOffsetB"), rightStartEdit_->text());
    state.insert(QStringLiteral("binaryCompareLength"), compareLengthEdit_->text());
    state.insert(QStringLiteral("binaryLineBytes"), lineBytesEdit_->text());
    state.insert(QStringLiteral("binaryBlockSizeMb"), blockSizeEdit_->text());
    state.insert(QStringLiteral("maxDifferences"), maxDiffEdit_->text());
    state.insert(QStringLiteral("showAllDifferences"), showAllDiffCheck_->isChecked());
    state.insert(QStringLiteral("stopAtMaxDifferences"), stopAtMaxCheck_->isChecked());
    QJsonArray bookmarks;
    for (quint64 bookmark : bookmarks_) {
        bookmarks.append(QString::number(bookmark));
    }
    state.insert(QStringLiteral("binaryBookmarks"), bookmarks);
    return state;
}

bool BinaryComparePage::restoreState(const QJsonObject& state, QString* error)
{
    Q_UNUSED(error);
    restoringState_ = true;
    leftFileEdit_->setText(state.value(QStringLiteral("binaryLeftPath")).toString());
    rightFileEdit_->setText(state.value(QStringLiteral("binaryRightPath")).toString());
    if (state.contains(QStringLiteral("binaryStartOffsetA"))) {
        leftStartEdit_->setText(state.value(QStringLiteral("binaryStartOffsetA")).toString());
    }
    if (state.contains(QStringLiteral("binaryStartOffsetB"))) {
        rightStartEdit_->setText(state.value(QStringLiteral("binaryStartOffsetB")).toString());
    }
    if (state.contains(QStringLiteral("binaryCompareLength"))) {
        compareLengthEdit_->setText(state.value(QStringLiteral("binaryCompareLength")).toString());
    }
    if (state.contains(QStringLiteral("binaryLineBytes"))) {
        lineBytesEdit_->setText(state.value(QStringLiteral("binaryLineBytes")).toString());
    }
    if (state.contains(QStringLiteral("binaryBlockSizeMb"))) {
        blockSizeEdit_->setText(state.value(QStringLiteral("binaryBlockSizeMb")).toString());
    }
    if (state.contains(QStringLiteral("maxDifferences"))) {
        maxDiffEdit_->setText(state.value(QStringLiteral("maxDifferences")).toString());
    }
    if (state.contains(QStringLiteral("showAllDifferences"))) {
        showAllDiffCheck_->setChecked(state.value(QStringLiteral("showAllDifferences")).toBool());
    }
    if (state.contains(QStringLiteral("stopAtMaxDifferences"))) {
        stopAtMaxCheck_->setChecked(state.value(QStringLiteral("stopAtMaxDifferences")).toBool());
    }
    bookmarks_.clear();
    for (const QJsonValue& bookmark : state.value(QStringLiteral("binaryBookmarks")).toArray()) {
        bookmarks_.append(bookmark.toString().toULongLong());
    }
    std::sort(bookmarks_.begin(), bookmarks_.end());
    bookmarks_.erase(std::unique(bookmarks_.begin(), bookmarks_.end()), bookmarks_.end());
    diffOverview_->setBookmarks(bookmarks_);
    restoreBookmarks_ = !bookmarks_.isEmpty();
    restoringState_ = false;
    setRunning(false);
    return true;
}

bool BinaryComparePage::rejectBusyDrop()
{
    if (!busy()) return false;
    setDropStatus(text("当前任务正在运行，请等待完成或取消后再拖放。"));
    return true;
}

void BinaryComparePage::setDropStatus(const QString& message)
{
    if (statusLabel_) {
        statusLabel_->setText(message);
    }
}

std::optional<bool> BinaryComparePage::dropSide(const QPoint& globalPos) const
{
    return workflowux::resolveDropSide(
        this, globalPos,
        {leftPathPane_, leftFileEdit_, leftHexEdit_},
        {rightPathPane_, rightFileEdit_, rightHexEdit_});
}

bool BinaryComparePage::handleDropPaths(const QStringList& paths,
                                        QWidget* target,
                                        const QPointF& position,
                                        std::optional<bool> forcedSide)
{
    if (rejectBusyDrop() || paths.isEmpty()) return true;
    std::optional<bool> side = forcedSide;
    if (!side) {
        const auto globalPos = (target && position.x() >= 0 && position.y() >= 0)
            ? std::optional<QPoint>(target->mapToGlobal(position.toPoint()))
            : std::nullopt;
        if (globalPos) {
            side = dropSide(*globalPos);
        }
        if (!side && target) {
            QWidget* cur = target;
            while (cur && cur != this) {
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
    }
    dropFiles(paths, side);
    return true;
}

void BinaryComparePage::bindHostSignals(QObject* receiver,
                                        const std::function<void()>& onInputsChanged,
                                        const std::function<void()>& onBusyChanged,
                                        const std::function<void()>& onDirtyChanged)
{
    if (!receiver) return;
    if (onInputsChanged) {
        connect(this, &BinaryComparePage::inputsChanged, receiver, [onInputsChanged]() {
            onInputsChanged();
        });
    }
    if (onBusyChanged) {
        connect(this, &BinaryComparePage::busyChanged, receiver, [onBusyChanged]() {
            onBusyChanged();
        });
    }
    if (onDirtyChanged) {
        connect(this, &BinaryComparePage::dirtyChanged, receiver, [onDirtyChanged](bool) {
            onDirtyChanged();
        });
    }
}

void BinaryComparePage::dropFiles(const QStringList& paths, std::optional<bool> side)
{
    if (rejectBusyDrop() || paths.isEmpty()) return;
    if (paths.size() == 1) {
        const bool rightSide = side.value_or(false);
        const bincompare::BinaryDropRequest req = {
            paths,
            rightSide ? bincompare::BinaryInputSide::Right : bincompare::BinaryInputSide::Left,
            false,
            !leftFileEdit_->text().trimmed().isEmpty(),
            !rightFileEdit_->text().trimmed().isEmpty()
        };
        const bincompare::BinaryDropDecision dec = bincompare::decideBinaryDrop(req);
        if (!dec.accepted) {
            setDropStatus(dec.error);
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
        (rightSide ? rightFileEdit_ : leftFileEdit_)->setText(paths.constFirst());
        refreshBinary(true);
        return;
    }

    const QFileInfo first(paths.at(0));
    const QFileInfo second(paths.at(1));
    if (first.isDir() != second.isDir()) {
        setDropStatus(text("拖放的两个项目必须同为文件或同为文件夹。"));
        return;
    }
    if (first.isDir() || second.isDir()) {
        setDropStatus(text("二进制比较仅支持拖放本地文件。"));
        return;
    }
    if (hasUnsavedEdits()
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
    refreshBinary(true);
}

void BinaryComparePage::setStatusMessage(const QString& message)
{
    if (statusLabel_) {
        statusLabel_->setText(message);
    }
}

void BinaryComparePage::focusLeftPath()
{
    leftFileEdit_->setFocus(Qt::ShortcutFocusReason);
    leftFileEdit_->selectAll();
}

QString BinaryComparePage::leftPath() const
{
    return leftFileEdit_->text().trimmed();
}

QString BinaryComparePage::rightPath() const
{
    return rightFileEdit_->text().trimmed();
}

void BinaryComparePage::browseLeftFile()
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

void BinaryComparePage::browseRightFile()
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

void BinaryComparePage::refreshBinary(bool autoCompare)
{
    if (busy()) return;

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
    setRunning(false);
    emit autoSessionRequested();
}

void BinaryComparePage::startCompare()
{
    if (busy()) {
        QMessageBox::warning(this, text("任务正在运行"), text("请等待当前比对或搜索任务结束。"));
        return;
    }
    const bool dynamicRecomparePending = recompareTimer_->isActive();
    recompareTimer_->stop();
    const auto restoreDynamicRecompare = [this, dynamicRecomparePending]() {
        if (dynamicRecomparePending) {
            recompareTimer_->start();
        }
    };
    if (hasUnsavedEdits()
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

    recompareTimer_->stop();
    delete recompareTempDir_;
    recompareTempDir_ = nullptr;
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
    leftHexEdit_->setFiles(pathA, pathB, options.startOffsetA, options.startOffsetB, options.compareLength);
    rightHexEdit_->setFiles(pathB, pathA, options.startOffsetB, options.startOffsetA, options.compareLength);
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
    emit autoSessionRequested();

    launchCompareTask(pathA, pathB);
}

void BinaryComparePage::launchCompareTask(const QString& pathA, const QString& pathB)
{
    struct BinaryRunPayload {
        bincompare::CompareResult result;
        QVector<bincompare::DifferenceRange> differences;
    };
    auto payload = std::make_shared<BinaryRunPayload>();
    const bincompare::CompareOptions options = lastOptions_;
    compareTaskHost_->start(
        [this, pathA, pathB, options, payload](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            const QByteArray pathAUtf8 = pathA.toUtf8();
            const QByteArray pathBUtf8 = pathB.toUtf8();
            payload->result = bincompare::compareFiles(
                pathAUtf8.constData(),
                pathBUtf8.constData(),
                options,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [this, &canceled](const bincompare::CompareProgress& progress) {
                    if (canceled.load(std::memory_order_acquire)) return;
                    const quint64 totalBytes = progress.totalBytes;
                    const quint64 bytesCompared = progress.bytesCompared;
                    const quint64 differencesFound = progress.differencesFound;
                    QMetaObject::invokeMethod(
                        this,
                        [this, totalBytes, bytesCompared, differencesFound]() {
                            if (compareTaskHost_ && compareTaskHost_->isRunning()
                                && !compareTaskHost_->isCancelRequested()) {
                                updateCompareProgress(totalBytes, bytesCompared, differencesFound);
                            }
                        },
                        Qt::QueuedConnection);
                });
            payload->differences.reserve(static_cast<int>(payload->result.differences.size()));
            for (const auto& d : payload->result.differences) {
                payload->differences.push_back(d);
            }
            comparetask::AsyncTaskOutcome out;
            out.ok = payload->result.ok;
            out.canceled = payload->result.canceled || canceled.load(std::memory_order_acquire);
            out.error = QString::fromUtf8(payload->result.error.c_str());
            if (out.error.isEmpty()) out.error = text("比较过程中发生未知错误");
            return out;
        },
        [this, payload](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || payload->result.canceled) {
                compareCanceled(payload->result.totalBytes,
                                payload->result.bytesCompared,
                                payload->differences);
            } else if (!out.ok || !payload->result.ok) {
                compareFailed(out.error,
                              payload->result.totalBytes,
                              payload->result.bytesCompared,
                              payload->differences);
            } else {
                compareCompleted(payload->result.totalBytes,
                                 payload->result.bytesCompared,
                                 payload->result.equal,
                                 payload->result.sizeDifferent,
                                 payload->result.maxDifferencesReached,
                                 payload->differences);
            }
            delete recompareTempDir_;
            recompareTempDir_ = nullptr;
            emit busyChanged();
        });
    setRunning(true);
}

void BinaryComparePage::invalidateEdit()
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
    leftHexEdit_->clearAlignmentRanges();
    rightHexEdit_->clearAlignmentRanges();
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

void BinaryComparePage::binaryContentEdited()
{
    if (busy()) return;

    recompareTimer_->stop();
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
    recompareTimer_->start();
}

void BinaryComparePage::startRecompare()
{
    if (!binaryResultStale_ || busy()) return;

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

    delete recompareTempDir_;
    recompareTempDir_ = new QTemporaryDir;
    if (!recompareTempDir_->isValid()) {
        const QString temporaryError = recompareTempDir_->errorString();
        delete recompareTempDir_;
        recompareTempDir_ = nullptr;
        statusLabel_->setText(text("无法创建动态重比临时目录：") + temporaryError);
        return;
    }

    const QString snapshotA = recompareTempDir_->filePath(QStringLiteral("left.bin"));
    const QString snapshotB = recompareTempDir_->filePath(QStringLiteral("right.bin"));
    if (!leftHexEdit_->writeSnapshot(snapshotA, &error)
            || !rightHexEdit_->writeSnapshot(snapshotB, &error)) {
        delete recompareTempDir_;
        recompareTempDir_ = nullptr;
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
    binaryUsesEdits_ = hasUnsavedEdits();

    progressBar_->setValue(0);
    timer_.restart();
    updateLabels(0, 0, 0);
    statusLabel_->setText(binaryUsesEdits_
                              ? text("正在动态重新比较当前未保存的二进制内容…")
                              : text("正在动态恢复原文件的二进制比较结果…"));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    launchCompareTask(snapshotA, snapshotB);
}

void BinaryComparePage::cancelTask()
{
    const bool isReplace = replaceTaskHost_ && replaceTaskHost_->isRunning();
    const bool isSearch = searchTaskHost_ && searchTaskHost_->isRunning();
    const bool isCompare = compareTaskHost_ && compareTaskHost_->isRunning();
    if (isCompare) {
        compareTaskHost_->requestCancel();
    } else if (isSearch) {
        searchTaskHost_->requestCancel();
    } else if (isReplace) {
        replaceTaskHost_->requestCancel();
    } else {
        return;
    }

    cancelAction_->setEnabled(false);
    const QString cancelText = isReplace ? text("正在取消全部替换...")
        : (isSearch ? text("正在取消搜索...") : text("正在取消比对..."));
    progressBar_->setFormat(cancelText + text(" %p%"));
    progressBar_->setToolTip(cancelText + text("。已比对 ") + comparedLabel_->text()
                             + text("，耗时 ") + elapsedLabel_->text());
    statusLabel_->setText(cancelText);
}

void BinaryComparePage::swapSides()
{
    if (busy()) return;
    if (hasUnsavedEdits()
        && QMessageBox::question(
               this,
               text("放弃未保存字节修改"),
               text("当前二进制视图包含未保存的字节修改，互换文件将丢失这些修改。是否继续？"),
               QMessageBox::Yes | QMessageBox::No,
               QMessageBox::No) != QMessageBox::Yes) {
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
    emit autoSessionRequested();
}

void BinaryComparePage::updateCompareProgress(quint64 totalBytes,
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

void BinaryComparePage::compareCompleted(quint64 totalBytes,
                                         quint64 bytesCompared,
                                         bool equal,
                                         bool sizeDifferent,
                                         bool maxDifferencesReached,
                                         const QVector<bincompare::DifferenceRange>& differences)
{
    const bool dynamicResult = recompareTempDir_ != nullptr;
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

void BinaryComparePage::compareCanceled(quint64 totalBytes,
                                        quint64 bytesCompared,
                                        const QVector<bincompare::DifferenceRange>& differences)
{
    const bool dynamicResult = recompareTempDir_ != nullptr;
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

void BinaryComparePage::compareFailed(const QString& error,
                                      quint64 totalBytes,
                                      quint64 bytesCompared,
                                      const QVector<bincompare::DifferenceRange>& differences)
{
    const bool dynamicResult = recompareTempDir_ != nullptr;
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

void BinaryComparePage::setRunning(bool running)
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
    showAsciiCheck_->setEnabled(!running);
    differencesOnlyAction_->setEnabled(!running && !differences_.isEmpty());
    saveLeftEditsAction_->setEnabled(!running && leftHexEdit_->hasEdits());
    saveRightEditsAction_->setEnabled(!running && rightHexEdit_->hasEdits());
    const bool hasLoaded = !lastLeftPath_.isEmpty() || leftHexEdit_->hasLoadedFile() || rightHexEdit_->hasLoadedFile();
    insertByteAction_->setEnabled(!running && hasLoaded);
    deleteByteAction_->setEnabled(!running && hasLoaded);
    undoEditAction_->setEnabled(!running
                                && (leftHexEdit_->canUndoEdit() || rightHexEdit_->canUndoEdit()));
    redoEditAction_->setEnabled(!running
                                && (leftHexEdit_->canRedoEdit() || rightHexEdit_->canRedoEdit()));
    const bool canCopy = !running && leftHexEdit_->hasLoadedFile() && rightHexEdit_->hasLoadedFile();
    copyLeftToRightAction_->setEnabled(canCopy);
    copyRightToLeftAction_->setEnabled(canCopy);
    startAction_->setEnabled(!running);
    cancelButton_->setVisible(running);
    cancelAction_->setEnabled(running);
    swapAction_->setEnabled(!running);
    jumpAction_->setEnabled(!running && !lastLeftPath_.isEmpty());
    const bool hasCurrentResult = !binaryResultStale_
        && lastReportStatus_ != binaryreport::Running;
    viewReportAction_->setEnabled(!running && hasCurrentResult && !lastLeftPath_.isEmpty());
    exportAction_->setEnabled(!running && hasCurrentResult && !lastLeftPath_.isEmpty());
    const bool canSearchSavedFiles = !running && !binaryResultStale_
        && !hasUnsavedEdits() && !lastLeftPath_.isEmpty();
    findAction_->setEnabled(!running && hasLoaded);
    findNextAction_->setEnabled(!running && hasSearchResult_ && !searchPattern_.isEmpty());
    findPreviousAction_->setEnabled(!running && hasSearchResult_ && !searchPattern_.isEmpty());
    replaceAction_->setEnabled(!running && hasLoaded);
    replaceAllAction_->setEnabled(canSearchSavedFiles && hasSearchResult_ && !searchPattern_.isEmpty());
    searchBar_->setBusy(running);
    searchBar_->setReplaceActionsEnabled(hasSearchResult_ && !searchPattern_.isEmpty(), running);
    toggleBookmarkAction_->setEnabled(!running && hasCurrentLogicalOffset_);
    previousBookmarkAction_->setEnabled(!running && !bookmarks_.isEmpty());
    nextBookmarkAction_->setEnabled(!running && !bookmarks_.isEmpty());
    clearBookmarksAction_->setEnabled(!running && !bookmarks_.isEmpty());
    emit busyChanged();
}

void BinaryComparePage::updateBinaryInfo()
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
