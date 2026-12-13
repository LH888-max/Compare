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
