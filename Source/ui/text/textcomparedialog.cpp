#include "textcomparedialog_internal.h"
#include "workflowux.h"

using namespace textcomparedialog_detail;

TextCompareDialog::TextCompareDialog(const QString& leftPath,
                                     const QString& rightPath,
                                     QWidget* parent,
                                     const workflowux::AppMenus& appMenus)
    : QDialog(parent),
      leftEdit_(new QComboBox(this)),
      rightEdit_(new QComboBox(this)),
      leftButton_(new QPushButton(text("浏览..."), this)),
      rightButton_(new QPushButton(text("浏览..."), this)),
      ignoreWhitespaceCheck_(new QCheckBox(text("忽略空白差异"), this)),
      ignoreLeadWsCheck_(new QCheckBox(text("行首空白"), this)),
      ignoreInnerWsCheck_(new QCheckBox(text("行中空白"), this)),
      ignoreTrailWsCheck_(new QCheckBox(text("行尾空白"), this)),
      ignoreCaseCheck_(new QCheckBox(text("忽略大小写"), this)),
      compareEolCheck_(new QCheckBox(text("比较换行"), this)),
      ignoreCommentsCheck_(new QCheckBox(text("忽略注释"), this)),
      orphansImportantCheck_(new QCheckBox(text("孤立行重要"), this)),
      ignoreRegexEdit_(new QLineEdit(this)),
      replacementRulesEdit_(new QLineEdit(this)),
      detectMovedCheck_(new QCheckBox(text("检测移动块"), this)),
      structuredFormatCombo_(new QComboBox(this)),
      alignModeCombo_(new QComboBox(this)),
      skewSpin_(new QSpinBox(this)),
      closenessCheck_(new QCheckBox(text("接近匹配"), this)),
      neverAlignCheck_(new QCheckBox(text("绝不对齐差异行"), this)),
      maxDifferencesSpin_(new QSpinBox(this)),
      stopAtMaxCheck_(new QCheckBox(text("达到保留上限后提前停止"), this)),
      titleBar_(new TextTitle(this)),
      advancedButton_(new QToolButton(this)),
      structuredTreeToggle_(new QToolButton(this)),
      advancedWidget_(new QWidget(this)),
      homeButton_(new QToolButton(this)),
      sessionsButton_(new QToolButton(this)),
      startButton_(new QToolButton(this)),
      cancelButton_(new QPushButton(text("取消"), this)),
      exportButton_(new QPushButton(text("导出报告"), this)),
      editButton_(new QPushButton(text("主窗格编辑"), this)),
      leftSaveButton_(new QToolButton(this)),
      rightSaveButton_(new QToolButton(this)),
      previousDifferenceButton_(new QToolButton(this)),
      nextDifferenceButton_(new QToolButton(this)),
      differenceListButton_(new QPushButton(text("显示差异列表"), this)),
      progressBar_(nullptr),
      statusIconLabel_(new QLabel(this)),
      statusLabel_(nullptr),
      comparisonStateLabel_(new QLabel(text("未比较"), this)),
      editModeLabel_(new QLabel(text("只读"), this)),
      encodingLabel_(new QLabel(QStringLiteral("UTF-8"), this)),
      loadTimeLabel_(new QLabel(text("用时 -"), this)),
      differencePositionLabel_(new QLabel(text("尚未比较"), this)),
      differenceDetailLabel_(new QLabel(this)),
      leftMetadataLabel_(new QLabel(this)),
      rightMetadataLabel_(new QLabel(this)),
      leftLineDetailLabel_(new QLabel(this)),
      rightLineDetailLabel_(new QLabel(this)),
      leftRulerWidget_(new QWidget(this)),
      rightRulerWidget_(new QWidget(this)),
      leftRulerLabel_(new QLabel(text("-:-"), leftRulerWidget_)),
      rightRulerLabel_(new QLabel(text("-:-"), rightRulerWidget_)),
      leftRulerFormatLabel_(new QLabel(text("默认文本"), leftRulerWidget_)),
      rightRulerFormatLabel_(new QLabel(text("默认文本"), rightRulerWidget_)),
      allFilterButton_(new QToolButton(this)),
      differencesFilterButton_(new QToolButton(this)),
      sameFilterButton_(new QToolButton(this)),
      contextFilterButton_(new QToolButton(this)),
      minorDifferencesButton_(new QToolButton(this)),
      copyButton_(new QToolButton(this)),
      copyToRightAction_(new QAction(this)),
      copyToLeftAction_(new QAction(this)),
      previousDifferenceAction_(new QAction(this)),
      nextDifferenceAction_(new QAction(this)),
      hexDetailsAction_(new QAction(this)),
      alignmentDetailsAction_(new QAction(this)),
      clearBookmarksAction_(new QAction(text("清空全部文本书签"), this)),
      alignWithAction_(new QAction(text("与另一侧对齐..."), this)),
      isolateLinesAction_(new QAction(text("隔离选中行"), this)),
      undoManualAlignmentAction_(new QAction(text("撤销手工对齐"), this)),
      redoManualAlignmentAction_(new QAction(text("重做手工对齐"), this)),
      clearManualAlignmentsAction_(new QAction(text("清空全部手工对齐"), this)),
      swapButton_(new QToolButton(this)),
      leftPreview_(new TextPreviewEdit(QStringLiteral("textLeftLineNumbers"),
                                       QStringLiteral("textCopySectionLeftToRight"),
                                       Qt::RightArrow, this)),
      rightPreview_(new TextPreviewEdit(QStringLiteral("textRightLineNumbers"),
                                        QStringLiteral("textCopySectionRightToLeft"),
                                        Qt::LeftArrow, this)),
      alignController_(new TextAlignController(leftPreview_, rightPreview_, this)),
      leftSyntaxHighlighter_(0),
      rightSyntaxHighlighter_(0),
      overview_(new DiffOverviewWidget(this)),
      gutter_(new TextDiffGutter(leftPreview_, rightPreview_, this)),
      table_(new QTableView(this)),
      model_(0),
      compareTaskHost_(new comparetask::AsyncTaskHost(this)),
      inlineRecompareTimer_(new QTimer(this)),
      differencesFound_(0),
      maxDifferencesReached_(false),
      pendingAlignLeft_(true),
      manualAlignmentPending_(false),
      comparisonAvailable_(false),
      previewDocumentsLoaded_(false),
      overviewUsesPreviewLines_(false),
      synchronizingPreviewScroll_(false),
      inlineEditing_(false),
      applyingInlineDocument_(false),
      currentDifference_(-1),
      previewFilter_(0),
      wrapSyncTimer_(new QTimer(this)),
      largeWindowHost_(new comparetask::AsyncTaskHost(this))
{
    wrapSyncTimer_->setSingleShot(true);
    connect(wrapSyncTimer_, &QTimer::timeout, this, &TextCompareDialog::syncSoftWrapHeights);
    auto* sessionStatusBar = new workflowux::ShellStatus(
        text("请选择左右两个文本文件。"), this);
    progressBar_ = sessionStatusBar->progressBar();
    statusLabel_ = sessionStatusBar->messageLabel();
    qRegisterMetaType<QVector<textcompare::TextDifference> >(
        "QVector<textcompare::TextDifference>");
    qRegisterMetaType<textcompare::TextProgress>("textcompare::TextProgress");
    qRegisterMetaType<comparetask::TaskState>("comparetask::TaskState");
    qRegisterMetaType<comparetask::TaskSummary>("comparetask::TaskSummary");
    qRegisterMetaType<texttask::TextTaskResult>("texttask::TextTaskResult");

    if (appMenus.session.isEmpty()) {
        QPalette textPalette = palette();
        textPalette.setColor(QPalette::Window, QColor(240, 240, 240));
        textPalette.setColor(QPalette::Button, QColor(240, 240, 240));
        textPalette.setColor(QPalette::Base, Qt::white);
        textPalette.setColor(QPalette::AlternateBase, QColor(252, 252, 252));
        textPalette.setColor(QPalette::Highlight, QColor(204, 232, 255));
        textPalette.setColor(QPalette::HighlightedText, Qt::black);
        setPalette(textPalette);
    }

    setWindowIcon(QIcon(QStringLiteral(":/app/app_icon.ico")));
    setWindowTitle(text("文本比较 - Compare"));
    if (appMenus.session.isEmpty()) {
        setWindowFlag(Qt::FramelessWindowHint, true);
#ifdef Q_OS_WIN
        applyCaption(this);
        QTimer::singleShot(0, this, [this]() {
            if (isWindow()) {
                applyCaption(this);
            }
        });
#endif
    }
    resize(1180, 720);
    setMinimumSize(760, 480);
    setAttribute(Qt::WA_DeleteOnClose);

    leftEdit_->setObjectName(QStringLiteral("textLeftPath"));
    rightEdit_->setObjectName(QStringLiteral("textRightPath"));
    leftButton_->setObjectName(QStringLiteral("textLeftBrowse"));
    rightButton_->setObjectName(QStringLiteral("textRightBrowse"));
    for (QComboBox* combo : {leftEdit_, rightEdit_}) {
        combo->setEditable(true);
        combo->setInsertPolicy(QComboBox::NoInsert);
        combo->setMaxCount(12);
        combo->setMaxVisibleItems(12);
        combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    leftEdit_->lineEdit()->setObjectName(QStringLiteral("textLeftPathEdit"));
    rightEdit_->lineEdit()->setObjectName(QStringLiteral("textRightPathEdit"));
    setPathText(leftEdit_, leftPath);
    setPathText(rightEdit_, rightPath);
    leftInputOrigin_ = leftPath.trimmed().isEmpty()
        ? texttask::TextInputOrigin::Unknown
        : texttask::TextInputOrigin::DirectPage;
    rightInputOrigin_ = rightPath.trimmed().isEmpty()
        ? texttask::TextInputOrigin::Unknown
        : texttask::TextInputOrigin::DirectPage;
    rememberCurrentPaths();
    for (QPushButton* button : {leftButton_, rightButton_}) {
        button->setText(QString());
        button->setIcon(apptheme::icon(apptheme::IconId::Open));
        button->setFlat(true);
        button->setFixedSize(24, 22);
    }
    leftButton_->setToolTip(text("选择左侧文件"));
    rightButton_->setToolTip(text("选择右侧文件"));
    ignoreWhitespaceCheck_->setObjectName(QStringLiteral("textIgnoreWhitespace"));
    ignoreLeadWsCheck_->setObjectName(QStringLiteral("textIgnoreLeadWs"));
    ignoreLeadWsCheck_->setToolTip(text("忽略每行开头的缩进与前导空白"));
    ignoreInnerWsCheck_->setObjectName(QStringLiteral("textIgnoreInnerWs"));
    ignoreInnerWsCheck_->setToolTip(text("将行内连续空白（空格/制表符）归一为单个空格"));
    ignoreTrailWsCheck_->setObjectName(QStringLiteral("textIgnoreTrailWs"));
    ignoreTrailWsCheck_->setToolTip(text("忽略每行末尾的尾随空白"));
    ignoreCaseCheck_->setObjectName(QStringLiteral("textIgnoreCase"));
    compareEolCheck_->setObjectName(QStringLiteral("textCompareEol"));
    compareEolCheck_->setToolTip(text("将 CRLF / LF / CR 换行符差异计入比较结果"));
    ignoreCommentsCheck_->setObjectName(QStringLiteral("textIgnoreComments"));
    ignoreCommentsCheck_->setToolTip(text("忽略常见语言注释（//、/* */、#、--），自动跳过字符串字面量内符号"));
    orphansImportantCheck_->setObjectName(QStringLiteral("textOrphansImportant"));
    orphansImportantCheck_->setChecked(true);
    orphansImportantCheck_->setToolTip(text("取消勾选后，仅含空白/注释/被正则忽略内容的单侧行将归类为不重要差异"));
    ignoreRegexEdit_->setObjectName(QStringLiteral("textIgnoreRegex"));
    ignoreRegexEdit_->setPlaceholderText(text("不重要文本正则（多条用 ; 分隔，如 \\d{4}-\\d{2}-\\d{2}）"));
    ignoreRegexEdit_->setToolTip(text("匹配的文本在比较时视为不重要内容；多条正则使用英文分号 ; 分隔"));
    ignoreRegexEdit_->setMinimumWidth(200);
    replacementRulesEdit_->setObjectName(QStringLiteral("textReplacementRules"));
    replacementRulesEdit_->setPlaceholderText(text("等价替换规则（如 foo=>bar; ^v1_=>v2_）"));
    replacementRulesEdit_->setToolTip(text("比对前按规则做等价替换（多条用 ; 分隔，支持正则表达式）"));
    replacementRulesEdit_->setMinimumWidth(180);
    detectMovedCheck_->setObjectName(QStringLiteral("textDetectMovedBlocks"));
    detectMovedCheck_->setChecked(true);
    detectMovedCheck_->setToolTip(text("自动识别左右两侧位置移动的相同代码块并在详情栏标注"));
    structuredFormatCombo_->setObjectName(QStringLiteral("textStructuredFormatCombo"));
    for (const auto fmt : {textcompare::StructuredFormat::None,
                           textcompare::StructuredFormat::Auto,
                           textcompare::StructuredFormat::Json,
                           textcompare::StructuredFormat::Yaml,
                           textcompare::StructuredFormat::Toml,
                           textcompare::StructuredFormat::Xml,
                           textcompare::StructuredFormat::Ini}) {
        structuredFormatCombo_->addItem(textcompare::structuredFormatLabel(fmt),
                                        static_cast<int>(fmt));
    }
    structuredFormatCombo_->setToolTip(
        text("比较前自动规范化 JSON / YAML / TOML / XML / INI（键排序与统一缩进），并可切换至原生树形语义对比视图"));
    alignModeCombo_->setObjectName(QStringLiteral("textAlignMode"));
    alignModeCombo_->addItem(textcompare::alignModeLabel(textcompare::AlignMode::Standard),
                             static_cast<int>(textcompare::AlignMode::Standard));
    alignModeCombo_->addItem(textcompare::alignModeLabel(textcompare::AlignMode::Myers),
                             static_cast<int>(textcompare::AlignMode::Myers));
    alignModeCombo_->addItem(textcompare::alignModeLabel(textcompare::AlignMode::Patience),
                             static_cast<int>(textcompare::AlignMode::Patience));
    alignModeCombo_->addItem(textcompare::alignModeLabel(textcompare::AlignMode::Unaligned),
                             static_cast<int>(textcompare::AlignMode::Unaligned));
    alignModeCombo_->setToolTip(text("选择行对齐算法：标准对齐、Myers O(ND)、Patience Diff 或不对齐"));
    skewSpin_->setObjectName(QStringLiteral("textSkewTolerance"));
    skewSpin_->setRange(1, 100000);
    skewSpin_->setValue(2000);
    skewSpin_->setSuffix(text(" 行"));
    skewSpin_->setToolTip(text("歪斜容差：允许搜索匹配的最大行偏移范围（默认 2000 行）"));
    closenessCheck_->setObjectName(QStringLiteral("textUseCloseness"));
    closenessCheck_->setChecked(true);
    closenessCheck_->setToolTip(text("标准对齐时在差异块内优先对齐相似度更高的修改行"));
    neverAlignCheck_->setObjectName(QStringLiteral("textNeverAlignDiffs"));
    neverAlignCheck_->setChecked(false);
    neverAlignCheck_->setToolTip(text("将未完全匹配的行拆分为仅左侧/仅右侧，不对齐为修改行"));
    maxDifferencesSpin_->setObjectName(QStringLiteral("textMaxDifferences"));
    stopAtMaxCheck_->setObjectName(QStringLiteral("textStopAtMaxDifferences"));
    advancedButton_->setObjectName(QStringLiteral("textAdvancedToggle"));
    structuredTreeToggle_->setObjectName(QStringLiteral("textStructuredTreeToggle"));
    structuredTreeToggle_->setText(text("树形"));
    structuredTreeToggle_->setToolTip(
        text("在纯文本视图与原生结构化语义树视图（JSON / YAML / TOML / XML / INI）之间一键切换"));
    structuredTreeToggle_->setCheckable(true);
    structuredTreeToggle_->setProperty("sectionToggle", true);
    advancedWidget_->setObjectName(QStringLiteral("textAdvancedOptions"));
    homeButton_->setObjectName(QStringLiteral("textToolbarHome"));
    sessionsButton_->setObjectName(QStringLiteral("textToolbarSessions"));
    startButton_->setObjectName(QStringLiteral("textStartButton"));
    cancelButton_->setObjectName(QStringLiteral("textCancelButton"));
    exportButton_->setObjectName(QStringLiteral("textExportButton"));
    editButton_->setObjectName(QStringLiteral("textEditButton"));
    leftSaveButton_->setObjectName(QStringLiteral("textLeftPathSavePlaceholder"));
    rightSaveButton_->setObjectName(QStringLiteral("textRightPathSavePlaceholder"));
    inlineRecompareTimer_->setObjectName(QStringLiteral("textInlineRecompareTimer"));
    inlineRecompareTimer_->setSingleShot(true);
    inlineRecompareTimer_->setInterval(300);
    previousDifferenceButton_->setObjectName(QStringLiteral("textPreviousDifference"));
    nextDifferenceButton_->setObjectName(QStringLiteral("textNextDifference"));
    differenceListButton_->setObjectName(QStringLiteral("textDifferenceListToggle"));
    differenceListButton_->setCheckable(true);
    previousDifferenceButton_->setProperty("compactAction", true);
    nextDifferenceButton_->setProperty("compactAction", true);
    differenceListButton_->setProperty("compactAction", true);
    progressBar_->setObjectName(QStringLiteral("textProgress"));
    statusIconLabel_->setObjectName(QStringLiteral("textStatusIcon"));
    statusLabel_->setObjectName(QStringLiteral("textStatus"));
    comparisonStateLabel_->setObjectName(QStringLiteral("textComparisonState"));
    editModeLabel_->setObjectName(QStringLiteral("textEditMode"));
    loadTimeLabel_->setObjectName(QStringLiteral("textLoadTime"));
    differencePositionLabel_->setObjectName(QStringLiteral("textDifferencePosition"));
    differenceDetailLabel_->setObjectName(QStringLiteral("textDifferenceDetail"));
    leftMetadataLabel_->setObjectName(QStringLiteral("textLeftMetadata"));
    rightMetadataLabel_->setObjectName(QStringLiteral("textRightMetadata"));
    leftLineDetailLabel_->setObjectName(QStringLiteral("textLeftLineDetail"));
    rightLineDetailLabel_->setObjectName(QStringLiteral("textRightLineDetail"));
    leftRulerWidget_->setObjectName(QStringLiteral("textLeftRuler"));
    rightRulerWidget_->setObjectName(QStringLiteral("textRightRuler"));
    leftRulerLabel_->setObjectName(QStringLiteral("textLeftRulerPosition"));
    rightRulerLabel_->setObjectName(QStringLiteral("textRightRulerPosition"));
    leftRulerFormatLabel_->setObjectName(QStringLiteral("textLeftRulerFormat"));
    rightRulerFormatLabel_->setObjectName(QStringLiteral("textRightRulerFormat"));
    allFilterButton_->setObjectName(QStringLiteral("textFilterAll"));
    differencesFilterButton_->setObjectName(QStringLiteral("textFilterDifferences"));
    sameFilterButton_->setObjectName(QStringLiteral("textFilterSame"));
    contextFilterButton_->setObjectName(QStringLiteral("textFilterContext"));
    minorDifferencesButton_->setObjectName(QStringLiteral("textFilterMinor"));
    encodingLabel_->setObjectName(QStringLiteral("textEncodingCapsule"));
    encodingLabel_->setToolTip(text("自动探测文本编码；当前支持 UTF-8 / UTF-16 / GB18030 无损回写"));
    encodingLabel_->setAccessibleName(text("文本编码格式"));
    encodingLabel_->setAccessibleDescription(encodingLabel_->toolTip());
    encodingLabel_->setProperty("textStatusSegment", true);
    encodingLabel_->setText(encodingCapsuleText(leftPath, rightPath));
    for (QToolButton* pill : {allFilterButton_, differencesFilterButton_, sameFilterButton_,
                              contextFilterButton_, minorDifferencesButton_}) {
        pill->setProperty("filterPill", true);
    }
    copyButton_->setObjectName(QStringLiteral("textToolbarCopy"));
    copyToRightAction_->setObjectName(QStringLiteral("textCopySectionToRightAction"));
    copyToLeftAction_->setObjectName(QStringLiteral("textCopySectionToLeftAction"));
    previousDifferenceAction_->setObjectName(
        QStringLiteral("textPreviousDifferenceAction"));
    nextDifferenceAction_->setObjectName(QStringLiteral("textNextDifferenceAction"));
    hexDetailsAction_->setObjectName(QStringLiteral("textHexDetailsAction"));
    alignmentDetailsAction_->setObjectName(QStringLiteral("textAlignmentDetailsAction"));
    clearBookmarksAction_->setObjectName(QStringLiteral("textClearBookmarksAction"));
    alignWithAction_->setObjectName(QStringLiteral("textAlignWithAction"));
    isolateLinesAction_->setObjectName(QStringLiteral("textIsolateLinesAction"));
    undoManualAlignmentAction_->setObjectName(
        QStringLiteral("textUndoManualAlignmentAction"));
    redoManualAlignmentAction_->setObjectName(
        QStringLiteral("textRedoManualAlignmentAction"));
    clearManualAlignmentsAction_->setObjectName(
        QStringLiteral("textClearManualAlignmentsAction"));
    swapButton_->setObjectName(QStringLiteral("textToolbarSwap"));
    leftPreview_->setObjectName(QStringLiteral("textLeftPreview"));
    rightPreview_->setObjectName(QStringLiteral("textRightPreview"));
    overview_->setObjectName(QStringLiteral("textDifferenceOverview"));
    overview_->setAccessibleName(text("文本差异概览"));
    overview_->setToolTip(text("差异概览：点击差异跳转；白色视口框表示当前可见范围，蓝色小三角表示当前行"));
    overview_->setFixedWidth(40);
    QPalette overviewPalette = overview_->palette();
    const bool darkOverview = !appMenus.session.isEmpty() && apptheme::isDark();
    if (darkOverview) {
        const apptheme::Tokens tk = apptheme::tokens(true);
        overviewPalette.setColor(QPalette::Base, tk.surface);
        overviewPalette.setColor(QPalette::AlternateBase, tk.elevated);
        overviewPalette.setColor(QPalette::Mid, tk.border);
        overviewPalette.setColor(QPalette::Highlight, tk.accent);
    } else {
        overviewPalette.setColor(QPalette::Base, QColor(240, 240, 240));
        overviewPalette.setColor(QPalette::AlternateBase, QColor(252, 252, 252));
        overviewPalette.setColor(QPalette::Mid, QColor(158, 158, 158));
        overviewPalette.setColor(QPalette::Highlight, Qt::white);
    }
    overview_->setPalette(overviewPalette);
    overview_->setDifferenceColors(
        darkOverview ? QColor(248, 113, 113) : QColor(239, 68, 68),
        apptheme::accentColor(darkOverview));
    overview_->showMarker(true);
    table_->setObjectName(QStringLiteral("textResults"));
    titleBar_->setIcon(windowIcon());
    titleBar_->setTitle(windowTitle());
    titleBar_->setAccessibleName(text("文本比较窗口标题栏"));
    titleBar_->setToolTip(text("拖动移动窗口，双击最大化或还原"));
    startButton_->setProperty("primaryAction", false);
    cancelButton_->setProperty("dangerAction", true);
    statusLabel_->setProperty("statusRole", true);
    for (QLabel* label : {comparisonStateLabel_, editModeLabel_, loadTimeLabel_}) {
        label->setProperty("textStatusSegment", true);
    }
    statusIconLabel_->setFixedSize(14, 18);
    statusIconLabel_->setAlignment(Qt::AlignCenter);
    statusIconLabel_->setAccessibleName(text("文本差异状态图标"));
    statusIconLabel_->setStyleSheet(QStringLiteral(
        "QLabel#textStatusIcon { color: #d00000; font-size: 12px; "
        "font-weight: 700; background: transparent; }"));
    statusIconLabel_->hide();
    comparisonStateLabel_->setAccessibleName(text("文本比较结果状态"));
    editModeLabel_->setAccessibleName(text("文本主窗格编辑模式"));
    loadTimeLabel_->setAccessibleName(text("文本比较用时"));
    model_ = new TextResultModel(&differences_, this);
    model_->setObjectName(QStringLiteral("textResultsModel"));
    table_->setModel(model_);

    maxDifferencesSpin_->setRange(1, 1000000);
    maxDifferencesSpin_->setValue(10000);
    stopAtMaxCheck_->setChecked(false);
    homeButton_->setText(text("主页"));
    sessionsButton_->setText(text("会话"));
    allFilterButton_->setText(text("全部"));
    differencesFilterButton_->setText(text("差异"));
    sameFilterButton_->setText(text("相同"));
    contextFilterButton_->setText(text("上下文"));
    minorDifferencesButton_->setText(text("次要"));
    advancedButton_->setText(text("规则"));
    copyButton_->setText(text("复制"));
    copyToRightAction_->setText(text("复制当前段到右侧"));
    copyToLeftAction_->setText(text("复制当前段到左侧"));
    previousDifferenceAction_->setText(text("上一处差异"));
    nextDifferenceAction_->setText(text("下一处差异"));
    previousDifferenceAction_->setToolTip(text("定位到上一条已保留差异"));
    nextDifferenceAction_->setToolTip(text("定位到下一条已保留差异"));
    previousDifferenceAction_->setEnabled(false);
    nextDifferenceAction_->setEnabled(false);
    hexDetailsAction_->setText(text("十六进制详情"));
    hexDetailsAction_->setCheckable(true);
    hexDetailsAction_->setToolTip(text("以只读 UTF-8 十六进制字节显示左右当前行"));
    alignmentDetailsAction_->setText(text("字符对齐详情"));
    alignmentDetailsAction_->setCheckable(true);
    alignmentDetailsAction_->setToolTip(
        text("显示当前行字符对齐；· 表示该侧缺少字符；编辑请使用编辑菜单"));
    clearBookmarksAction_->setToolTip(text("清空当前文本比较的全部编号书签"));
    clearBookmarksAction_->setEnabled(false);
    alignWithAction_->setToolTip(
        text("选择当前侧连续源行，再单击另一侧目标行；重新比较会清空手工对齐"));
    isolateLinesAction_->setToolTip(
        text("让当前侧选中的连续源行独立显示；不会修改文件内容"));
    undoManualAlignmentAction_->setToolTip(text("撤销上一次手工对齐显示调整"));
    redoManualAlignmentAction_->setToolTip(text("重做上一次手工对齐显示调整"));
    clearManualAlignmentsAction_->setToolTip(text("清空当前比较结果的全部手工对齐"));
    for (QAction* action : {alignWithAction_, isolateLinesAction_,
                            undoManualAlignmentAction_, redoManualAlignmentAction_,
                            clearManualAlignmentsAction_}) {
        action->setEnabled(false);
    }
    QActionGroup* detailModeGroup = new QActionGroup(this);
    detailModeGroup->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
    detailModeGroup->addAction(hexDetailsAction_);
    detailModeGroup->addAction(alignmentDetailsAction_);
    previousDifferenceButton_->setText(text("上一处"));
    nextDifferenceButton_->setText(text("下一处"));
    swapButton_->setText(text("交换"));
    startButton_->setText(text("重新比较"));
    homeButton_->setIcon(apptheme::icon(apptheme::IconId::Home));
    sessionsButton_->setIcon(apptheme::icon(apptheme::IconId::Sessions));
    allFilterButton_->setIcon(apptheme::icon(apptheme::IconId::FilterAll));
    differencesFilterButton_->setIcon(apptheme::icon(apptheme::IconId::FilterDiff));
    sameFilterButton_->setIcon(apptheme::icon(apptheme::IconId::FilterSame));
    contextFilterButton_->setIcon(apptheme::icon(apptheme::IconId::FilterContext));
    minorDifferencesButton_->setIcon(apptheme::icon(apptheme::IconId::FilterMinor));
    advancedButton_->setIcon(apptheme::icon(apptheme::IconId::Rules));
    structuredTreeToggle_->setIcon(apptheme::icon(apptheme::IconId::Structure));
    copyButton_->setIcon(apptheme::icon(apptheme::IconId::CopyRight));
    nextDifferenceButton_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    previousDifferenceButton_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    swapButton_->setIcon(apptheme::icon(apptheme::IconId::Swap));
    startButton_->setIcon(apptheme::icon(apptheme::IconId::Reload));
    const bool embeddedMode = !appMenus.session.isEmpty();
    const QList<QToolButton*> toolbarButtons = {
        homeButton_, sessionsButton_, allFilterButton_, differencesFilterButton_,
        sameFilterButton_, contextFilterButton_, minorDifferencesButton_, advancedButton_,
        structuredTreeToggle_,
        copyButton_, previousDifferenceButton_, nextDifferenceButton_,
        swapButton_, startButton_
    };
    for (QToolButton* button : toolbarButtons) {
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setIconSize(QSize(16, 16));
        button->setFixedHeight(embeddedMode ? 28 : 44);
        button->setMinimumWidth(48);
        button->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    }
    homeButton_->setToolTip(text("返回 Compare 主页"));
    sessionsButton_->setToolTip(text("当前文本比较会话命令"));
    allFilterButton_->setToolTip(text("显示全部行"));
    differencesFilterButton_->setToolTip(text("只显示差异行"));
    sameFilterButton_->setToolTip(text("只显示相同行"));
    contextFilterButton_->setToolTip(text("显示差异及前后各三行上下文"));
    minorDifferencesButton_->setToolTip(
        text("忽略不重要差异：开启后隐藏空白/大小写/注释/正则等次要差异；关闭后以蓝色高亮展示次要差异"));
    minorDifferencesButton_->setCheckable(true);
    minorDifferencesButton_->setChecked(false);
    advancedButton_->setToolTip(text("打开文本比较规则"));
    copyButton_->setToolTip(text("选择当前差异段的复制方向"));
    nextDifferenceButton_->setToolTip(text("下一差异区段 (F8)"));
    previousDifferenceButton_->setToolTip(text("上一差异区段 (F7)"));
    swapButton_->setToolTip(text("交换左右文本并重新比较"));
    startButton_->setToolTip(text("重新比较左右文本 (F5)"));
    editButton_->setToolTip(text("在当前左右主窗格中直接编辑，并动态重新比较未保存内容。"));
    minorDifferencesButton_->setEnabled(true);
    QMenu* copyMenu = new QMenu(copyButton_);
    copyMenu->addAction(copyToRightAction_);
    copyMenu->addAction(copyToLeftAction_);
    copyButton_->setMenu(copyMenu);
    copyButton_->setPopupMode(QToolButton::InstantPopup);
    copyButton_->setAccessibleName(text("复制当前差异段"));
    leftPreview_->setCopyName(text("将当前差异段复制到右侧"));
    rightPreview_->setCopyName(text("将当前差异段复制到左侧"));
    if (appMenus.session.isEmpty()) {
        const QString selectedToolButtonStyle = QStringLiteral(
            "QToolButton { background: #f7f9fb; color: #1f2933; "
            "border: 1px solid #c7d3df; border-radius: 3px; padding: 2px 7px; }"
            "QToolButton:hover:enabled { background: #eef6fc; "
            "border-color: #7cb7e3; color: #075985; }"
            "QToolButton:pressed:enabled { background: #dcecf8; }"
            "QToolButton:checked { background-color: #cce8ff; "
            "border-color: #99d1ff; color: #000000; }"
            "QToolButton:checked:hover { background-color: #b8dcf8; "
            "border-color: #66bfff; }"
            "QToolButton:disabled { background: #f1f4f7; color: #8794a1; "
            "border-color: #d7dee6; }");
        for (QToolButton* button : toolbarButtons) {
            button->setStyleSheet(selectedToolButtonStyle);
        }
    }
    advancedButton_->setProperty("sectionToggle", true);
    advancedButton_->setCheckable(true);
    progressBar_->setRange(0, 1000);
    progressBar_->setValue(0);
    progressBar_->hide();
    leftPreview_->setReadOnly(true);
    rightPreview_->setReadOnly(true);
    leftPreview_->setLineWrapMode(QPlainTextEdit::NoWrap);
    rightPreview_->setLineWrapMode(QPlainTextEdit::NoWrap);
    leftPreview_->setPlaceholderText(text("选择一处差异后显示左侧内容"));
    rightPreview_->setPlaceholderText(text("选择一处差异后显示右侧内容"));
    leftPreview_->setToolTip(text("已过滤行以带加号的摘要条显示；单击摘要条可在左右两侧同步展开"));
    rightPreview_->setToolTip(text("已过滤行以带加号的摘要条显示；单击摘要条可在左右两侧同步展开"));
    leftPreview_->setAccessibleDescription(leftPreview_->toolTip());
    rightPreview_->setAccessibleDescription(rightPreview_->toolTip());
    const QFont fixedFont = apptheme::monoFont();
    leftPreview_->setFont(fixedFont);
    rightPreview_->setFont(fixedFont);
    leftSyntaxHighlighter_ = new TextSyntaxHighlighter(leftPreview_);
    leftSyntaxHighlighter_->setObjectName(QStringLiteral("textLeftSyntaxHighlighter"));
    rightSyntaxHighlighter_ = new TextSyntaxHighlighter(rightPreview_);
    rightSyntaxHighlighter_->setObjectName(QStringLiteral("textRightSyntaxHighlighter"));
    leftLineDetailLabel_->setFont(fixedFont);
    rightLineDetailLabel_->setFont(fixedFont);
    leftRulerLabel_->setFont(fixedFont);
    rightRulerLabel_->setFont(fixedFont);
    leftRulerFormatLabel_->setFont(fixedFont);
    rightRulerFormatLabel_->setFont(fixedFont);
    for (QWidget* widget : {leftRulerWidget_, rightRulerWidget_}) {
        widget->setFixedHeight(18);
        widget->setAccessibleName(text("文本行详情标尺"));
        widget->setToolTip(text("显示当前光标行:列；默认文本表示当前使用默认文本规则"));
    }
    for (QLabel* label : {leftRulerLabel_, rightRulerLabel_}) {
        label->setMinimumWidth(64);
        label->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    }
    for (QLabel* label : {leftRulerFormatLabel_, rightRulerFormatLabel_}) {
        label->setAlignment(Qt::AlignCenter);
    }
    leftLineDetailLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    rightLineDetailLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    leftLineDetailLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    rightLineDetailLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    for (QLabel* label : {leftLineDetailLabel_, rightLineDetailLabel_}) {
        label->setFixedHeight(22);
        label->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
        label->setProperty("textLineDetail", true);
    }
    differenceDetailLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    differencePositionLabel_->hide();
    differenceDetailLabel_->hide();

    QButtonGroup* filterGroup = new QButtonGroup(this);
    filterGroup->setExclusive(true);
    const QList<QToolButton*> filterButtons = {
        allFilterButton_, differencesFilterButton_, sameFilterButton_, contextFilterButton_
    };
    for (QToolButton* button : filterButtons) {
        button->setCheckable(true);
        button->setAutoRaise(true);
        filterGroup->addButton(button);
    }
    allFilterButton_->setChecked(true);
    for (const QString& entry : settingsstore::readFilterHistory(QStringLiteral("text/leftPathHistory"))) {
        if (!entry.trimmed().isEmpty() && leftEdit_->findText(entry, Qt::MatchFixedString) < 0) {
            leftEdit_->addItem(entry);
        }
    }
    for (const QString& entry : settingsstore::readFilterHistory(QStringLiteral("text/rightPathHistory"))) {
        if (!entry.trimmed().isEmpty() && rightEdit_->findText(entry, Qt::MatchFixedString) < 0) {
            rightEdit_->addItem(entry);
        }
    }
    leftEdit_->setCurrentIndex(-1);
    rightEdit_->setCurrentIndex(-1);
    setPathText(leftEdit_, leftPath);
    setPathText(rightEdit_, rightPath);

    QGridLayout* paths = new QGridLayout;
    QLabel* leftPathLabel = new QLabel(this);
    QLabel* rightPathLabel = new QLabel(this);
    leftPathLabel->setText(text("A"));
    rightPathLabel->setText(text("B"));
    leftPathLabel->setObjectName(QStringLiteral("textLeftPathSideBadge"));
    rightPathLabel->setObjectName(QStringLiteral("textRightPathSideBadge"));
    for (QLabel* label : {leftPathLabel, rightPathLabel}) {
        label->setAlignment(Qt::AlignCenter);
        label->setFixedWidth(24);
        label->setToolTip(text("路径侧标识"));
        label->setAccessibleName(text("文本路径侧标识"));
    }
    workflowux::configurePathField(leftPathLabel, leftEdit_, leftButton_,
                                   text("左侧文本路径"));
    workflowux::configurePathField(rightPathLabel, rightEdit_, rightButton_,
                                   text("右侧文本路径"));
    leftEdit_->setFixedHeight(22);
    rightEdit_->setFixedHeight(22);
    if (appMenus.session.isEmpty()) {
        const QString pathEditStyle = QStringLiteral(
            "QComboBox {"
            " background: #ffffff;"
            " border: 1px solid #b6c7d8;"
            " min-height: 20px; max-height: 20px; padding-top: 0px; padding-bottom: 0px;"
            " padding-left: 2px;"
            " padding-right: 16px;"
            " selection-background-color: #cce8ff;"
            " selection-color: #000000;"
            "}"
            "QComboBox:focus {"
            " border: 1px solid #7aaad6;"
            "}"
            "QComboBox::drop-down {"
            " width: 14px;"
            " border-left: 0px;"
            "}"
            "QComboBox QLineEdit {"
            " border: 0px;"
            " min-height: 0px; padding-top: 0px; padding-bottom: 0px;"
            " padding-left: 0px;"
            " padding-right: 0px;"
            " selection-background-color: #cce8ff;"
            " selection-color: #000000;"
            "}"
            "QComboBox QAbstractItemView {"
            " background: #ffffff;"
            " border: 1px solid #b6c7d8;"
            " selection-background-color: #cce8ff;"
            " selection-color: #000000;"
            "}");
        leftEdit_->setStyleSheet(pathEditStyle);
        rightEdit_->setStyleSheet(pathEditStyle);
    } else {
        const QString compactPathEditStyle = QStringLiteral(
            "QComboBox { min-height: 20px; max-height: 20px; padding-top: 0px; padding-bottom: 0px; padding-left: 4px; padding-right: 16px; }"
            "QComboBox::drop-down { width: 14px; border-left: 0px; }"
            "QComboBox QLineEdit { border: 0px; min-height: 0px; padding: 0px; }");
        leftEdit_->setStyleSheet(compactPathEditStyle);
        rightEdit_->setStyleSheet(compactPathEditStyle);
    }
    for (QToolButton* button : {leftSaveButton_, rightSaveButton_}) {
        button->setFixedSize(20, 22);
        button->setAutoRaise(true);
        button->setEnabled(false);
        button->setIcon(apptheme::icon(apptheme::IconId::Save));
        button->setToolTip(text("进入主窗格编辑后，可保存这一侧的未保存内容。"));
        button->setAccessibleDescription(button->toolTip());
    }
    leftSaveButton_->setAccessibleName(text("保存左侧文本"));
    rightSaveButton_->setAccessibleName(text("保存右侧文本"));
    paths->addWidget(leftPathLabel, 0, 0);
    paths->addWidget(leftEdit_, 0, 1);
    paths->addWidget(leftButton_, 0, 2);
    paths->addWidget(leftSaveButton_, 0, 3);
    paths->addWidget(rightPathLabel, 0, 4);
    paths->addWidget(rightEdit_, 0, 5);
    paths->addWidget(rightButton_, 0, 6);
    paths->addWidget(rightSaveButton_, 0, 7);
    paths->setContentsMargins(0, 0, 0, 0);
    paths->setHorizontalSpacing(4);
    paths->setColumnStretch(1, 1);
    paths->setColumnStretch(5, 1);
    QWidget* pathContent = new QWidget(this);
    // Keep the 24x22 browse and 20x22 save buttons even inside a styled main window.
    pathContent->setStyleSheet(QStringLiteral(
        "QPushButton, QToolButton { padding: 0px; min-height: 20px; max-height: 20px; border-width: 1px; }"
        "QPushButton { min-width: 22px; max-width: 22px; }"
        "QToolButton { min-width: 18px; max-width: 18px; }"));
    pathContent->setLayout(paths);

    TextCompareUiCtx ctx;
    ctx.leftPath = leftPath;
    ctx.rightPath = rightPath;
    ctx.embeddedMode = embeddedMode;
    ctx.sessionStatusBar = sessionStatusBar;
    ctx.leftPathLabel = leftPathLabel;
    ctx.rightPathLabel = rightPathLabel;
    ctx.pathContent = pathContent;
    buildWorkspaceLayout(&ctx, appMenus);
    buildMenusAndShell(&ctx, appMenus);
    connectDialogSignals(ctx);

    workflowux::configureExport(exportButton_, text("当前文本差异及完整比较结果"));
    workflowux::installStandardShortcuts(this, startButton_, cancelButton_,
                                         previousDifferenceButton_, nextDifferenceButton_);
    workflowux::installLinkedFontZoom(this, {leftPreview_, rightPreview_, detailAlignView_});
    workflowux::setTabSequence({leftEdit_, leftButton_, rightEdit_, rightButton_,
                                startButton_, cancelButton_, previousDifferenceButton_,
                                nextDifferenceButton_, advancedButton_, exportButton_,
                                leftPreview_, leftPreview_->copyButton(), rightPreview_,
                                rightPreview_->copyButton()});
    workflowux::setShellAction(homeButton_, workflowux::ShellHome);
    workflowux::setShellAction(sessionsButton_, workflowux::ShellSessions);
    workflowux::setShellAction(startButton_, workflowux::ShellReload);
    workflowux::setShellAction(allFilterButton_, workflowux::ShellAll);
    workflowux::setShellAction(differencesFilterButton_,
                                            workflowux::ShellDifferences);
    workflowux::setShellAction(sameFilterButton_, workflowux::ShellSame);
    workflowux::setShellAction(previousDifferenceButton_,
                                            workflowux::ShellPreviousDifference);
    workflowux::setShellAction(nextDifferenceButton_,
                                            workflowux::ShellNextDifference);
    workflowux::setShellAction(swapButton_, workflowux::ShellSwap);
    workflowux::setShellAction(recompareAction_, workflowux::ShellReload);
    workflowux::setShellAction(swapAction_, workflowux::ShellSwap);
    workflowux::setShellAction(previousDifferenceAction_,
                                            workflowux::ShellPreviousDifference);
    workflowux::setShellAction(nextDifferenceAction_,
                                            workflowux::ShellNextDifference);
    const workflowux::ShellActionId filterActionIds[] = {
        workflowux::ShellAll,
        workflowux::ShellDifferences,
        workflowux::ShellSame
    };
    for (int index = 0; index < 3; ++index) {
        workflowux::setShellAction(filterActions_[index],
                                                filterActionIds[index]);
    }
    leftLineDetailLabel_->setText(text("» -"));
    rightLineDetailLabel_->setText(text("» -"));
    auto* escShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escShortcut, &QShortcut::activated, this, [this]() {
        if (manualAlignmentPending_) {
            manualAlignmentPending_ = false;
            syncAlign();
            statusLabel_->setText(text("已取消手动对齐。"));
            return;
        }
        if (findBar_ && findBar_->isVisible()) {
            findBar_->closeBar();
            return;
        }
        if (advancedButton_ && advancedButton_->isChecked()) {
            advancedButton_->setChecked(false);
        }
    });
    setRunning(false);
    workflowux::embedShell(this);
}

TextCompareDialog::~TextCompareDialog()
{
    cancelLargeFileWindow();
    if (largeWindowHost_) largeWindowHost_->cancelAndWait();
    if (alignController_) alignController_->cancelAndWait();
    if (compareTaskHost_) {
        compareTaskHost_->cancelAndWait();
    }
}

