#include "binarycomparepage.h"
#include "apptheme.h"
#include "asynctaskhost.h"
#include "binarysession.h"
#include "comparesession.h"
#include "diffoverviewwidget.h"
#include "filecomparer.h"
#include "filereplacer.h"
#include "filesearcher.h"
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
#include <QResizeEvent>
#include "settingsstore.h"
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

const int kBinaryRecompareMs = 350;

QLineEdit* makeParamEdit(QWidget* parent, const QString& initial)
{
    auto* edit = new QLineEdit(initial, parent);
    edit->setMaximumWidth(84);
    edit->setFixedHeight(24);
    return edit;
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
    progressBar_->setMinimumWidth(120);
    progressBar_->setMaximumWidth(180);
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
    QToolButton* swapBtn = makeBarButton(QStringLiteral("binarySwapButton"), swapAction_);
    QToolButton* reloadBtn = makeBarButton(QStringLiteral("binaryReloadButton"), reloadAction_);

    parameterToggle_ = new QToolButton(this);
    parameterToggle_->setObjectName(QStringLiteral("parameterToggle"));
    parameterToggle_->setText(text("参数与规则"));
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
    commandLayout->addButton(prevBtn, ResponsiveCommandBar::Essential, text("上一处"));
    commandLayout->addButton(nextBtn, ResponsiveCommandBar::Essential, text("下一处"));
    commandLayout->addButton(copyRightBtn, ResponsiveCommandBar::Secondary, text("复制到右"));
    commandLayout->addButton(copyLeftBtn, ResponsiveCommandBar::Secondary, text("复制到左"));
    commandLayout->addButton(parameterToggle_, ResponsiveCommandBar::Essential, text("参数与规则"));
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
        const QString lineLabel = autoLineBytes_
            ? text("%1 字节/行（自动）").arg(effectiveLineBytes())
            : lineBytesEdit_->text().trimmed() + text(" 字节/行");
        const QString summary = range
            + text(" · ") + lineLabel
            + text(" · ") + blockSizeEdit_->text().trimmed()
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
    legendEqualLabel_ = new QLabel(this);
    legendDiffLabel_ = new QLabel(this);
    legendCurrentLabel_ = new QLabel(this);
    legendBookmarkLabel_ = new QLabel(this);
    legendLayout->addWidget(legendEqualLabel_);
    legendLayout->addWidget(legendDiffLabel_);
    legendLayout->addWidget(legendCurrentLabel_);
    legendLayout->addWidget(legendBookmarkLabel_);
    legendLayout->addStretch(1);
    viewModeLabel_ = new QLabel(text("显示：全部内容"), this);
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
    mainSplitter->setHandleWidth(1);
    if (QSplitterHandle* h = mainSplitter->handle(1)) {
        h->setEnabled(false);
    }
    mainSplitter->setSizes(QList<int>() << 30 << 1200);

    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    auto* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(searchBar_);
    sessionContentLayout->addWidget(mainSplitter, 1);
    sessionContentLayout->addWidget(inspectorBar_);

    sessionAdvancedLayout->addWidget(legendFrame);
    auto* sessionHeader = new workflowux::CompareShellHeader(ruleFrame, pathFrame, this);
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
            syncBookmarksToViews();
            setRunning(false);
        }
    };
    connect(leftFileEdit_, &QLineEdit::textEdited, this, discardLoadedBookmarks);
    connect(rightFileEdit_, &QLineEdit::textEdited, this, discardLoadedBookmarks);
    connect(leftFileEdit_, &QLineEdit::textChanged, this, &BinaryComparePage::updateBinaryInfo);
    connect(rightFileEdit_, &QLineEdit::textChanged, this, &BinaryComparePage::updateBinaryInfo);
    connect(lineBytesEdit_, &QLineEdit::textEdited, this, [this]() {
        autoLineBytes_ = false;
    });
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
    applyAutoLineBytes();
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

void BinaryComparePage::openFindBar(bool showReplace)
{
    if (busy()) return;
    searchBar_->setTargetLeft(activeHexView() != rightHexEdit_);
    searchBar_->open(showReplace);
}

void BinaryComparePage::findNext()
{
    if (searchPattern_.isEmpty() || !hasSearchResult_) {
        if (!searchBar_->patternText().trimmed().isEmpty()) {
            beginSearch(false, false);
        } else {
            openFindBar(false);
        }
        return;
    }
    beginSearch(true, false);
}

void BinaryComparePage::findPrevious()
{
    if (searchPattern_.isEmpty() || !hasSearchResult_) {
        if (!searchBar_->patternText().trimmed().isEmpty()) {
            beginSearch(false, true);
        } else {
            openFindBar(false);
        }
        return;
    }
    beginSearch(true, true);
}

void BinaryComparePage::beginSearch(bool repeat, bool backwards)
{
    if (busy()) return;
    if (lastLeftPath_.isEmpty() || lastRightPath_.isEmpty()) {
        searchBar_->setStatusMessage(text("请先完成一次比对后再搜索"), true);
        statusLabel_->setText(text("请先完成一次比对，再搜索指定范围。"));
        return;
    }

    HexViewWidget* targetView = (repeat ? searchTargetLeft_ : searchBar_->targetLeft())
        ? leftHexEdit_ : rightHexEdit_;
    if (!repeat) {
        const QString input = searchBar_->patternText();
        searchTargetLeft_ = searchBar_->targetLeft();
        targetView = searchTargetLeft_ ? leftHexEdit_ : rightHexEdit_;
        QByteArray pattern;
        QByteArray mask;
        QString error;
        if (searchBar_->isHexFormat()) {
            if (!HexSearchBar::parseHexSearchPattern(input, &pattern, &mask, &error)) {
                searchBar_->setStatusMessage(error, true);
                return;
            }
        } else {
            pattern = input.toUtf8();
            if (pattern.isEmpty()) {
                searchBar_->setStatusMessage(text("搜索文本不能为空"), true);
                return;
            }
        }
        if (pattern.size() > 1024 * 1024) {
            searchBar_->setStatusMessage(text("单次搜索内容不能超过 1 MB"), true);
            return;
        }
        const QString targetPath = searchTargetLeft_ ? lastLeftPath_ : lastRightPath_;
        const quint64 baseOffset = searchTargetLeft_ ? lastOptions_.startOffsetA : lastOptions_.startOffsetB;
        const quint64 fileSize = (targetView && targetView->hasEdits())
            ? targetView->logicalFileSize()
            : (QFileInfo(targetPath).size() >= 0 ? static_cast<quint64>(QFileInfo(targetPath).size()) : 0);
        if ((!targetView || !targetView->hasEdits()) && QFileInfo(targetPath).size() < 0) {
            searchBar_->setStatusMessage(text("文件不存在或起始偏移超出范围"), true);
            return;
        }
        if (fileSize < baseOffset) {
            searchBar_->setStatusMessage(text("文件不存在或起始偏移超出范围"), true);
            return;
        }
        const quint64 available = fileSize - baseOffset;
        const quint64 endOffset = lastOptions_.compareLength == 0
            ? fileSize
            : baseOffset + qMin(lastOptions_.compareLength, available);

        const bool sameQuery = hasSearchResult_
            && searchPattern_ == pattern
            && searchMask_ == mask
            && searchPath_ == targetPath
            && searchBaseOffset_ == baseOffset
            && searchEndOffset_ == endOffset;
        if (sameQuery) {
            repeat = true;
        } else {
            searchPattern_ = pattern;
            searchMask_ = mask;
            searchDescription_ = input;
            searchPath_ = targetPath;
            searchBaseOffset_ = baseOffset;
            searchEndOffset_ = endOffset;
            hasSearchResult_ = false;
        }
    } else if (searchPattern_.isEmpty() || !hasSearchResult_) {
        return;
    }

    std::shared_ptr<QTemporaryDir> tempSnapDir;
    QString effectiveSearchPath = searchPath_;
    if (targetView && targetView->hasEdits()) {
        const bool reuseSnap = searchSnapDir_ && searchSnapDir_->isValid()
            && searchSnapLeft_ == searchTargetLeft_
            && !searchSnapPath_.isEmpty()
            && QFileInfo::exists(searchSnapPath_);
        if (!reuseSnap) {
            auto freshDir = std::make_shared<QTemporaryDir>();
            if (!freshDir->isValid()) {
                searchBar_->setStatusMessage(text("无法创建临时目录以搜索未保存修改"), true);
                return;
            }
            const QString snapPath = freshDir->filePath(QStringLiteral("search_edited.bin"));
            QString snapErr;
            if (!targetView->writeSnapshot(snapPath, &snapErr)) {
                searchBar_->setStatusMessage(snapErr.isEmpty() ? text("准备未保存搜索内容失败") : snapErr, true);
                return;
            }
            searchSnapDir_ = freshDir;
            searchSnapPath_ = snapPath;
            searchSnapLeft_ = searchTargetLeft_;
        }
        tempSnapDir = searchSnapDir_;
        effectiveSearchPath = searchSnapPath_;
        const quint64 snapSize = static_cast<quint64>(QFileInfo(effectiveSearchPath).size());
        const quint64 available = snapSize >= searchBaseOffset_ ? (snapSize - searchBaseOffset_) : 0;
        searchEndOffset_ = lastOptions_.compareLength == 0
            ? snapSize
            : searchBaseOffset_ + qMin(lastOptions_.compareLength, available);
    }

    quint64 startOffset = searchBaseOffset_;
    quint64 endOffset = searchEndOffset_;
    if (repeat) {
        if (backwards) {
            if (lastSearchOffset_ <= searchBaseOffset_) {
                searchBar_->setStatusMessage(text("已到范围开头"));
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
                searchBar_->setStatusMessage(text("已到范围末尾"));
                statusLabel_->setText(text("已到搜索范围末尾，没有更晚的匹配。"));
                setRunning(false);
                return;
            }
            startOffset = lastSearchOffset_ + 1;
        }
    }

    progressBar_->setValue(0);
    searchBar_->setStatusMessage(text("搜索中..."));
    statusLabel_->setText((backwards ? text("正在反向搜索") : text("正在搜索"))
                          + (searchTargetLeft_ ? text("左侧 A：") : text("右侧 B："))
                          + searchDescription_);

    auto resultBox = std::make_shared<binsearch::SearchResult>();
    const QString path = effectiveSearchPath;
    const QByteArray pattern = searchPattern_;
    const QByteArray mask = searchMask_;
    const bool targetLeft = searchTargetLeft_;
    searchTaskHost_->start(
        [path, tempSnapDir, pattern, mask, startOffset, endOffset, backwards, targetLeft, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            const binsearch::CancelCallback cancel = [&canceled]() {
                return canceled.load(std::memory_order_acquire);
            };
            const binsearch::ProgressCallback progress = [backwards, targetLeft, &report](
                                                             quint64 totalBytes,
                                                             quint64 bytesScanned) {
                const int pct = totalBytes == 0 ? 0
                    : static_cast<int>(qMin<quint64>(1000, bytesScanned * 1000 / totalBytes));
                report(pct, 1000,
                       (backwards ? text("正在反向搜索") : text("正在搜索"))
                           + (targetLeft ? text("左侧 A，已扫描 ") : text("右侧 B，已扫描 "))
                           + formatBytes(bytesScanned) + text(" / ") + formatBytes(totalBytes));
            };
            *resultBox = backwards
                ? binsearch::searchFileBackwardMasked(path, pattern, mask,
                                                      startOffset, endOffset,
                                                      8ll * 1024ll * 1024ll,
                                                      cancel, progress)
                : binsearch::searchFileMasked(path, pattern, mask,
                                              startOffset, endOffset,
                                              8ll * 1024ll * 1024ll,
                                              cancel, progress);
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error;
            return out;
        },
        [this, repeat, backwards, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || resultBox->canceled) {
                searchBar_->setStatusMessage(text("已取消"));
                statusLabel_->setText(text("搜索已取消，已扫描 ") + formatBytes(resultBox->bytesScanned));
            } else if (!out.ok || !resultBox->ok) {
                hasSearchResult_ = false;
                searchBar_->setStatusMessage(text("搜索失败"), true);
                statusLabel_->setText(text("搜索失败：") + out.error);
            } else {
                progressBar_->setValue(progressBar_->maximum());
                if (resultBox->found || !repeat) {
                    hasSearchResult_ = resultBox->found;
                }
                if (resultBox->found) {
                    lastSearchOffset_ = resultBox->offset;
                    const quint64 logicalOffset = resultBox->offset - searchBaseOffset_;
                    showOffset(logicalOffset,
                               searchTargetLeft_, !searchTargetLeft_,
                               resultBox->offset, static_cast<quint64>(searchPattern_.size()));
                    const QString hitMsg = (searchTargetLeft_ ? text("A ") : text("B "))
                        + formatHexOffset(resultBox->offset);
                    searchBar_->setStatusMessage(text("命中 ") + hitMsg);
                    statusLabel_->setText(text("搜索命中：") + hitMsg
                                          + text("，逻辑偏移 ") + formatHexOffset(logicalOffset));
                } else {
                    const QString missMsg = repeat
                        ? (backwards ? text("已到搜索范围开头，没有更早的匹配。") : text("已到搜索范围末尾，没有更晚的匹配。"))
                        : text("搜索完成：指定范围内没有找到匹配内容。");
                    searchBar_->setStatusMessage(repeat ? text("无更多匹配") : text("未找到"), !repeat);
                    statusLabel_->setText(missMsg);
                }
            }
            setRunning(false);
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
}

void BinaryComparePage::replaceSearchResult()
{
    if (!hasSearchResult_ || searchPattern_.isEmpty() || busy()) return;
    HexViewWidget* view = searchTargetLeft_ ? leftHexEdit_ : rightHexEdit_;
    QByteArray replacement;
    QString error;
    const QString rawReplacement = searchBar_->replacementText();
    if (searchBar_->isHexFormat()) {
        if (!HexSearchBar::parseHexPattern(rawReplacement, &replacement, &error)) {
            searchBar_->setStatusMessage(error, true);
            return;
        }
        if (replacement.size() != searchPattern_.size()) {
            searchBar_->setStatusMessage(text("十六进制替换当前仅支持等长字节"), true);
            return;
        }
    } else {
        replacement = rawReplacement.toUtf8();
        if (replacement.isEmpty()) {
            searchBar_->setStatusMessage(text("替换文本不能为空（如需删除请使用全部替换）"), true);
            return;
        }
    }
    const quint64 logicalOffset = lastSearchOffset_ - searchBaseOffset_;
    const bool ok = (replacement.size() == searchPattern_.size())
        ? view->replaceBytes(logicalOffset, replacement)
        : view->replaceRange(logicalOffset, static_cast<quint64>(searchPattern_.size()), replacement);
    if (!ok) {
        searchBar_->setStatusMessage(text("匹配范围已失效，请重新搜索"), true);
        hasSearchResult_ = false;
        setRunning(false);
        return;
    }
    view->setSearchRange(0, 0);
    hasSearchResult_ = false;
    searchBar_->setStatusMessage(text("已替换当前匹配"));
    setRunning(false);
}

void BinaryComparePage::replaceAllSearch()
{
    if (!hasSearchResult_ || searchPattern_.isEmpty() || busy()) {
        openFindBar(true);
        return;
    }
    if (hasUnsavedEdits()) {
        searchBar_->setStatusMessage(text("请先保存或撤销两侧字节修改"), true);
        return;
    }
    const QString input = searchBar_->replacementText();
    QByteArray replacement;
    QString error;
    if (searchBar_->isHexFormat()) {
        if (!input.trimmed().isEmpty()
                && !HexSearchBar::parseHexPattern(input, &replacement, &error)) {
            searchBar_->setStatusMessage(error, true);
            return;
        }
    } else {
        replacement = input.toUtf8();
    }
    const QString sideName = searchTargetLeft_ ? text("左侧 A") : text("右侧 B");
    if (QMessageBox::question(this,
                              text("确认全部替换"),
                              text("将在%1的当前比较范围内查找全部非重叠匹配并保存修改；"
                                   "替换内容可以改变文件长度。"
                                   "此操作不进入编辑撤销栈；取消或失败不会修改原文件。是否继续？")
                                  .arg(sideName),
                              QMessageBox::Yes | QMessageBox::No,
                              QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    progressBar_->setValue(0);
    statusLabel_->setText(text("正在全部替换 ") + sideName + text("..."));
    hasSearchResult_ = false;
    recompareAfterReplace_ = false;
    auto resultBox = std::make_shared<binreplace::ReplaceResult>();
    const QString path = searchPath_;
    const QByteArray pattern = searchPattern_;
    const QByteArray mask = searchMask_;
    const quint64 baseOffset = searchBaseOffset_;
    const quint64 endOffset = searchEndOffset_;
    replaceTaskHost_->start(
        [path, pattern, mask, replacement, baseOffset, endOffset, sideName, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            *resultBox = binreplace::replaceMasked(
                path, pattern, mask, replacement, baseOffset, endOffset,
                8ll * 1024ll * 1024ll,
                [&canceled]() { return canceled.load(std::memory_order_acquire); },
                [sideName, &report](quint64 totalBytes, quint64 bytesProcessed, quint64 replacements) {
                    const int pct = totalBytes == 0 ? 0
                        : static_cast<int>(qMin<quint64>(1000, bytesProcessed * 1000 / totalBytes));
                    report(pct, 1000,
                           text("正在全部替换 ") + sideName + text("：")
                               + formatBytes(bytesProcessed) + text(" / ")
                               + formatBytes(totalBytes) + text("，已替换 ")
                               + QString::number(replacements) + text(" 处"));
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error;
            return out;
        },
        [this, sideName, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || resultBox->canceled) {
                statusLabel_->setText(text("全部替换已取消，原文件未修改；已处理 ")
                                      + formatBytes(resultBox->bytesProcessed));
            } else if (!out.ok || !resultBox->ok) {
                statusLabel_->setText(text("全部替换失败，原文件未修改：") + out.error);
            } else {
                progressBar_->setValue(progressBar_->maximum());
                if (resultBox->replacements == 0) {
                    statusLabel_->setText(sideName + text("没有找到可替换的匹配，原文件未修改。"));
                } else {
                    statusLabel_->setText(sideName + text("已替换 ")
                                          + QString::number(resultBox->replacements)
                                          + text(" 处，正在重新比对。"));
                    recompareAfterReplace_ = true;
                }
            }
            setRunning(false);
            if (recompareAfterReplace_) {
                recompareAfterReplace_ = false;
                startCompare();
            }
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
}
