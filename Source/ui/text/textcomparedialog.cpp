#include "textcomparedialog_internal.h"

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
      previewFilter_(1)
{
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
                           textcompare::StructuredFormat::Xml,
                           textcompare::StructuredFormat::Ini}) {
        structuredFormatCombo_->addItem(textcompare::structuredFormatLabel(fmt),
                                        static_cast<int>(fmt));
    }
    structuredFormatCombo_->setToolTip(
        text("比较前自动规范化 JSON / XML / INI（键排序与统一缩进），消除纯格式噪音差异"));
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
    inlineRecompareTimer_->setInterval(350);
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
    hexDetailsAction_->setToolTip(text("以有界只读 UTF-8 字节显示左右当前行"));
    alignmentDetailsAction_->setText(text("字符对齐详情"));
    alignmentDetailsAction_->setCheckable(true);
    alignmentDetailsAction_->setToolTip(
        text("有界显示当前行字符对齐；· 表示该侧缺少字符；编辑请使用编辑菜单"));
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
    nextDifferenceButton_->setText(text("下一段"));
    previousDifferenceButton_->setText(text("上一段"));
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
    copyButton_->setIcon(apptheme::icon(apptheme::IconId::CopyRight));
    nextDifferenceButton_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    previousDifferenceButton_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    swapButton_->setIcon(apptheme::icon(apptheme::IconId::Swap));
    startButton_->setIcon(apptheme::icon(apptheme::IconId::Reload));
    const bool embeddedMode = !appMenus.session.isEmpty();
    const QList<QToolButton*> toolbarButtons = {
        homeButton_, sessionsButton_, allFilterButton_, differencesFilterButton_,
        sameFilterButton_, contextFilterButton_, minorDifferencesButton_, advancedButton_,
        copyButton_, nextDifferenceButton_, previousDifferenceButton_,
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
    minorDifferencesButton_->setChecked(true);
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
    differencesFilterButton_->setChecked(true);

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

    ResponsiveCommandBar* controls = new ResponsiveCommandBar(
        QStringLiteral("textCommandBar"), this);
    controls->setProperty("sessionSection", QStringLiteral("commandBar"));
    controls->setProperty("responsiveWideWidth", 900);
    controls->setProperty("responsiveCompactWidth", 800);
    const auto addSeparator = [controls](ResponsiveCommandBar::Priority priority) {
        QFrame* separator = new QFrame(controls);
        separator->setFrameShape(QFrame::VLine);
        separator->setFrameShadow(QFrame::Sunken);
        separator->setFixedWidth(2);
        controls->addAuxiliaryWidget(separator, priority);
    };
    if (!embeddedMode) {
        controls->addButton(homeButton_, ResponsiveCommandBar::Secondary);
        controls->addButton(sessionsButton_, ResponsiveCommandBar::Secondary);
        addSeparator(ResponsiveCommandBar::Secondary);
    } else {
        homeButton_->hide();
        sessionsButton_->hide();
    }
    controls->addButton(allFilterButton_, ResponsiveCommandBar::Essential);
    controls->addButton(differencesFilterButton_, ResponsiveCommandBar::Essential);
    controls->addButton(sameFilterButton_, ResponsiveCommandBar::Essential);
    controls->addButton(contextFilterButton_, ResponsiveCommandBar::Essential);
    controls->addButton(minorDifferencesButton_, ResponsiveCommandBar::Secondary);
    addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(advancedButton_, ResponsiveCommandBar::Secondary);
    addSeparator(ResponsiveCommandBar::Secondary);
    controls->addButton(copyButton_, ResponsiveCommandBar::WideOnly);
    controls->addButton(nextDifferenceButton_, ResponsiveCommandBar::Essential);
    controls->addButton(previousDifferenceButton_, ResponsiveCommandBar::Essential);
    addSeparator(ResponsiveCommandBar::Essential);
    controls->addButton(swapButton_, ResponsiveCommandBar::Secondary);
    controls->addButton(startButton_, ResponsiveCommandBar::Essential);
    controls->addStretch(1);
    for (QPushButton* button : {cancelButton_, exportButton_, editButton_,
                                differenceListButton_}) {
        button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        button->hide();
    }

    QWidget* sessionAdvancedRow = new QWidget(this);
    sessionAdvancedRow->setObjectName(QStringLiteral("sessionAdvancedRow"));
    QVBoxLayout* sessionAdvancedLayout = new QVBoxLayout(sessionAdvancedRow);
    sessionAdvancedLayout->setContentsMargins(0, 0, 0, 0);
    sessionAdvancedLayout->setSpacing(0);
    QVBoxLayout* advancedRoot = new QVBoxLayout(advancedWidget_);
    advancedRoot->setContentsMargins(0, 2, 0, 2);
    advancedRoot->setSpacing(4);
    QHBoxLayout* advancedRow1 = new QHBoxLayout;
    advancedRow1->setContentsMargins(0, 0, 0, 0);
    advancedRow1->setSpacing(8);
    advancedRow1->addWidget(ignoreWhitespaceCheck_);
    advancedRow1->addWidget(ignoreCaseCheck_);
    advancedRow1->addWidget(new QLabel(text("最多保留差异"), this));
    advancedRow1->addWidget(maxDifferencesSpin_);
    advancedRow1->addWidget(stopAtMaxCheck_);
    advancedRow1->addStretch(1);
    QHBoxLayout* advancedRow2 = new QHBoxLayout;
    advancedRow2->setContentsMargins(0, 0, 0, 0);
    advancedRow2->setSpacing(8);
    advancedRow2->addWidget(new QLabel(text("对齐算法"), this));
    advancedRow2->addWidget(alignModeCombo_);
    advancedRow2->addWidget(new QLabel(text("结构化预处理"), this));
    advancedRow2->addWidget(structuredFormatCombo_);
    exportNormalizedButton_ = new QPushButton(text("导出规范化文件"), this);
    exportNormalizedButton_->setObjectName(QStringLiteral("textExportNormalizedButton"));
    exportNormalizedButton_->setProperty("compactAction", true);
    exportNormalizedButton_->setToolTip(
        text("将当前 JSON / XML / INI 规范化结果一键导出为独立文件"));
    exportNormalizedButton_->setEnabled(false);
    connect(exportNormalizedButton_, &QPushButton::clicked,
            this, &TextCompareDialog::promptExportNormalized);
    advancedRow2->addWidget(exportNormalizedButton_);
    advancedRow2->addWidget(new QLabel(text("歪斜容差"), this));
    advancedRow2->addWidget(skewSpin_);
    advancedRow2->addWidget(closenessCheck_);
    advancedRow2->addWidget(neverAlignCheck_);
    advancedRow2->addStretch(1);
    QHBoxLayout* advancedRow3 = new QHBoxLayout;
    advancedRow3->setContentsMargins(0, 0, 0, 0);
    advancedRow3->setSpacing(6);
    advancedRow3->addWidget(ignoreLeadWsCheck_);
    advancedRow3->addWidget(ignoreInnerWsCheck_);
    advancedRow3->addWidget(ignoreTrailWsCheck_);
    advancedRow3->addWidget(compareEolCheck_);
    advancedRow3->addWidget(ignoreCommentsCheck_);
    advancedRow3->addWidget(orphansImportantCheck_);
    advancedRow3->addWidget(ignoreRegexEdit_, 1);
    advancedRow3->addWidget(replacementRulesEdit_, 1);
    advancedRow3->addWidget(detectMovedCheck_);
    advancedRoot->addLayout(advancedRow1);
    advancedRoot->addLayout(advancedRow2);
    advancedRoot->addLayout(advancedRow3);
    sessionAdvancedLayout->addWidget(advancedWidget_);
    advancedWidget_->hide();
    sessionAdvancedRow->hide();

    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setAlternatingRowColors(true);
    table_->verticalHeader()->setVisible(false);
    table_->horizontalHeader()->setStretchLastSection(true);
    const int colWidths[5] = {76, 84, 84, 84, 84};
    for (int column = 0; column < 5; ++column) {
        table_->horizontalHeader()->setSectionResizeMode(column, QHeaderView::Interactive);
        table_->setColumnWidth(column, colWidths[column]);
    }
    table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);

    QLabel* leftPaneTitle = new QLabel(text("左侧内容 A"), this);
    leftPaneTitle->setObjectName(QStringLiteral("textLeftPaneTitle"));
    QLabel* rightPaneTitle = new QLabel(text("右侧内容 B"), this);
    rightPaneTitle->setObjectName(QStringLiteral("textRightPaneTitle"));
    leftPaneTitle->hide();
    rightPaneTitle->hide();
    QFrame* leftPreviewGroup = new QFrame(this);
    leftPreviewGroup->setObjectName(QStringLiteral("textLeftPane"));
    leftPreviewGroup->setFrameShape(QFrame::StyledPanel);
    QVBoxLayout* leftPreviewLayout = new QVBoxLayout(leftPreviewGroup);
    leftPreviewLayout->setContentsMargins(0, 0, 0, 0);
    leftPreviewLayout->setSpacing(0);
    leftPreviewLayout->addWidget(leftPaneTitle);
    leftPreviewLayout->addWidget(leftPreview_);
    QHBoxLayout* leftRulerLayout = new QHBoxLayout(leftRulerWidget_);
    leftRulerLayout->setContentsMargins(4, 0, 4, 0);
    leftRulerLayout->setSpacing(0);
    leftRulerLayout->addWidget(leftRulerLabel_);
    leftRulerLayout->addWidget(leftRulerFormatLabel_, 1);
    leftRulerLayout->addSpacing(64);
    leftPreviewLayout->addWidget(leftRulerWidget_);
    QFrame* rightPreviewGroup = new QFrame(this);
    rightPreviewGroup->setObjectName(QStringLiteral("textRightPane"));
    for (auto* widget : QList<QWidget*>{leftEdit_, leftButton_, leftSaveButton_, leftPathLabel,
                                        leftPreviewGroup, leftMetadataLabel_, leftLineDetailLabel_}) {
        widget->setProperty("textDropRight", false);
    }
    for (auto* widget : QList<QWidget*>{rightEdit_, rightButton_, rightSaveButton_, rightPathLabel,
                                        rightPreviewGroup, rightMetadataLabel_, rightLineDetailLabel_}) {
        widget->setProperty("textDropRight", true);
    }
    rightPreviewGroup->setFrameShape(QFrame::StyledPanel);
    QVBoxLayout* rightPreviewLayout = new QVBoxLayout(rightPreviewGroup);
    rightPreviewLayout->setContentsMargins(0, 0, 0, 0);
    rightPreviewLayout->setSpacing(0);
    rightPreviewLayout->addWidget(rightPaneTitle);
    rightPreviewLayout->addWidget(rightPreview_);
    QHBoxLayout* rightRulerLayout = new QHBoxLayout(rightRulerWidget_);
    rightRulerLayout->setContentsMargins(4, 0, 4, 0);
    rightRulerLayout->setSpacing(0);
    rightRulerLayout->addWidget(rightRulerLabel_);
    rightRulerLayout->addWidget(rightRulerFormatLabel_, 1);
    rightRulerLayout->addSpacing(64);
    rightPreviewLayout->addWidget(rightRulerWidget_);

    QFrame* mainContent = new QFrame(this);
    mainContent->setObjectName(QStringLiteral("textMainContent"));
    mainContent->setProperty("sessionSection", QStringLiteral("content"));
    QSplitter* paneSplitter = new QSplitter(Qt::Horizontal, mainContent);
    paneSplitter->setObjectName(QStringLiteral("textPaneSplitter"));
    paneSplitter->setChildrenCollapsible(false);
    paneSplitter->setHandleWidth(4);
    paneSplitter->setOpaqueResize(true);
    paneSplitter->addWidget(leftPreviewGroup);
    paneSplitter->addWidget(gutter_);
    paneSplitter->addWidget(rightPreviewGroup);
    paneSplitter->setStretchFactor(0, 1);
    paneSplitter->setStretchFactor(1, 0);
    paneSplitter->setStretchFactor(2, 1);

    QHBoxLayout* mainContentLayout = new QHBoxLayout(mainContent);
    mainContentLayout->setContentsMargins(0, 0, 0, 0);
    mainContentLayout->setSpacing(0);
    mainContentLayout->addWidget(overview_);
    mainContentLayout->addSpacing(1);
    mainContentLayout->addWidget(paneSplitter, 1);

    QSplitter* contentSplitter = new QSplitter(Qt::Vertical, this);
    contentSplitter->setObjectName(QStringLiteral("textContentSplitter"));
    contentSplitter->addWidget(mainContent);
    contentSplitter->addWidget(table_);
    contentSplitter->setStretchFactor(0, 3);
    contentSplitter->setStretchFactor(1, 1);
    table_->hide();
    QWidget* sessionContent = new QWidget(this);
    sessionContent->setObjectName(QStringLiteral("sessionContent"));
    QVBoxLayout* sessionContentLayout = new QVBoxLayout(sessionContent);
    sessionContentLayout->setContentsMargins(0, 0, 0, 0);
    sessionContentLayout->setSpacing(0);
    sessionContentLayout->addWidget(contentSplitter, 1);

    findBar_ = new TextFindBar(sessionContent);
    sessionContentLayout->addWidget(findBar_);

    leftPreview_->setFocusHandler([this]() { lastFocusedRight_ = false; });
    rightPreview_->setFocusHandler([this]() { lastFocusedRight_ = true; });

    connect(findBar_, &TextFindBar::findRequested, this, &TextCompareDialog::runFind);
    connect(findBar_, &TextFindBar::replaceRequested, this, &TextCompareDialog::runReplace);
    connect(findBar_, &TextFindBar::criteriaChanged, this, &TextCompareDialog::updateFindMatchSummary);
    connect(findBar_, &TextFindBar::closed, this, [this]() {
        if (TextPreviewEdit* ed = focusedPreview()) ed->setFocus();
        else leftPreview_->setFocus();
    });
    QShortcut* findSc = new QShortcut(QKeySequence::Find, this);
    workflowux::bindCustomShortcut(findSc, QStringLiteral("find"), QKeySequence::Find);
    findSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findSc, &QShortcut::activated, this, [this]() { showFindBar(false); });
    QShortcut* replaceSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+H")), this);
    workflowux::bindCustomShortcut(replaceSc, QStringLiteral("replace"), QKeySequence(QStringLiteral("Ctrl+H")));
    replaceSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(replaceSc, &QShortcut::activated, this, [this]() { showFindBar(true); });
    QShortcut* findNextSc = new QShortcut(QKeySequence(Qt::Key_F3), this);
    findNextSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findNextSc, &QShortcut::activated, this, [this]() {
        if (findBar_->isVisible() && !findBar_->needle().isEmpty()) runFind(false);
        else showFindBar();
    });
    QShortcut* findPrevSc = new QShortcut(QKeySequence(QStringLiteral("Shift+F3")), this);
    findPrevSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findPrevSc, &QShortcut::activated, this, [this]() {
        if (findBar_->isVisible() && !findBar_->needle().isEmpty()) runFind(true);
        else showFindBar();
    });
    QShortcut* gotoSc = new QShortcut(QKeySequence(QStringLiteral("Ctrl+G")), this);
    workflowux::bindCustomShortcut(gotoSc, QStringLiteral("goToLine"), QKeySequence(QStringLiteral("Ctrl+G")));
    gotoSc->setContext(Qt::WidgetWithChildrenShortcut);
    connect(gotoSc, &QShortcut::activated, this, &TextCompareDialog::goToLinePrompt);

    auto* topArea = new workflowux::CompareShellHeader(controls, pathContent, this);
    topArea->setProperty("sessionSection", QStringLiteral("header"));
    topArea->setFixedHeight(128);
    leftMetadataLabel_->setText(fileMetadataText(leftPath));
    rightMetadataLabel_->setText(fileMetadataText(rightPath));
    QWidget* metadataPanel = new QWidget(topArea);
    metadataPanel->setObjectName(QStringLiteral("textFileInfoPanel"));
    QHBoxLayout* metadataLayout = new QHBoxLayout(metadataPanel);
    metadataLayout->setContentsMargins(0, 0, 0, 0);
    metadataLayout->addWidget(leftMetadataLabel_, 1);
    metadataLayout->addWidget(rightMetadataLabel_, 1);
    auto* topLayout = static_cast<QVBoxLayout*>(topArea->layout());
    topLayout->setContentsMargins(0, 0, 0, 0);
    topLayout->setSpacing(2);
    QMenuBar* menuBar = new QMenuBar(this);
    menuBar->setObjectName(QStringLiteral("sessionMenuBar"));
    if (appMenus.session.isEmpty()) {
        menuBar->setStyleSheet(QStringLiteral(
            "QMenuBar { background-color: #ffffff; }"
            "QMenuBar::item:selected { background-color: #cce8ff; }"));
    }
    const auto addButtonAction = [menuBar](QMenu* menu,
                                           const QString& title,
                                           QAbstractButton* button) {
        QAction* action = menu->addAction(title);
        action->setCheckable(button->isCheckable());
        QObject::connect(action, &QAction::triggered, button, [button]() { button->click(); });
        QObject::connect(menu, &QMenu::aboutToShow, action, [action, button]() {
            action->setEnabled(button->isEnabled());
            if (button->isCheckable()) action->setChecked(button->isChecked());
        });
        return action;
    };
    QMenu* sessionMenu = menuBar->addMenu(text("会话(S)"));
    if (!appMenus.session.isEmpty()) {
        sessionMenu->addActions(appMenus.session);
        sessionMenu->addSeparator();
    }
    recompareAction_ = new QAction(text("重新比较"), this);
    cancelAction_ = new QAction(text("取消"), this);
    recompareAction_->setObjectName(QStringLiteral("textStartButtonMenuAction"));
    cancelAction_->setObjectName(QStringLiteral("textCancelButtonMenuAction"));
    sessionMenu->addAction(recompareAction_);
    sessionMenu->addAction(cancelAction_);
    swapAction_ = new QAction(text("交换"), this);
    swapAction_->setObjectName(QStringLiteral("textSwapAction"));
    swapAction_->setToolTip(text("交换左右文本并重新比较"));
    sessionMenu->addAction(swapAction_);
    connect(swapAction_, &QAction::changed, swapButton_, [this]() {
        swapButton_->setEnabled(swapAction_->isEnabled());
    });
    connect(swapButton_, &QToolButton::clicked, swapAction_, &QAction::trigger);
    connect(recompareAction_, &QAction::triggered, this, &TextCompareDialog::startCompare);
    connect(cancelAction_, &QAction::triggered, this, &TextCompareDialog::cancelCompare);
    connect(recompareAction_, &QAction::changed, startButton_, [this]() {
        startButton_->setEnabled(recompareAction_->isEnabled());
    });
    connect(cancelAction_, &QAction::changed, cancelButton_, [this]() {
        cancelButton_->setEnabled(cancelAction_->isEnabled());
    });
    sessionsButton_->setMenu(sessionMenu);
    sessionsButton_->setPopupMode(QToolButton::InstantPopup);
    QMenu* fileMenu = menuBar->addMenu(text("文件(F)"));
    addButtonAction(fileMenu, text("选择左侧文件..."), leftButton_);
    addButtonAction(fileMenu, text("选择右侧文件..."), rightButton_);
    addButtonAction(fileMenu, text("保存左侧文本"), leftSaveButton_);
    addButtonAction(fileMenu, text("保存右侧文本"), rightSaveButton_);
    QAction* saveLeftFormatAct = fileMenu->addAction(text("另存左侧（转换编码/换行）..."));
    saveLeftFormatAct->setObjectName(QStringLiteral("textSaveLeftFormatAction"));
    connect(saveLeftFormatAct, &QAction::triggered, this, [this]() { saveInlineWithFormat(false); });
    QAction* saveRightFormatAct = fileMenu->addAction(text("另存右侧（转换编码/换行）..."));
    saveRightFormatAct->setObjectName(QStringLiteral("textSaveRightFormatAction"));
    connect(saveRightFormatAct, &QAction::triggered, this, [this]() { saveInlineWithFormat(true); });
    addButtonAction(fileMenu, text("导出报告..."), exportButton_);
    exportNormalizedAction_ = fileMenu->addAction(text("导出规范化文件..."));
    exportNormalizedAction_->setObjectName(QStringLiteral("textExportNormalizedAction"));
    exportNormalizedAction_->setEnabled(false);
    connect(exportNormalizedAction_, &QAction::triggered,
            this, &TextCompareDialog::promptExportNormalized);
    QAction* mergeOutputAct = fileMenu->addAction(text("两方合并输出到新文件..."));
    mergeOutputAct->setObjectName(QStringLiteral("textMergeOutputAction"));
    connect(mergeOutputAct, &QAction::triggered, this, [this]() {
        const QString left = inputPath(false);
        const QString right = inputPath(true);
        if (left.isEmpty() || right.isEmpty()) {
            QMessageBox::information(this, text("两方合并输出"), text("请先选择左侧和右侧文本文件。"));
            return;
        }
        emit openTextMergeRequested(left, right);
    });
    fileMenu->addSeparator();
    printPreviewAction_ = fileMenu->addAction(text("打印预览..."));
    printPreviewAction_->setObjectName(QStringLiteral("textPrintPreviewAction"));
    printPreviewAction_->setEnabled(false);
    connect(printPreviewAction_, &QAction::triggered, this, &TextCompareDialog::printPreview);
    exportPdfAction_ = fileMenu->addAction(text("导出 PDF..."));
    exportPdfAction_->setObjectName(QStringLiteral("textExportPdfAction"));
    exportPdfAction_->setEnabled(false);
    connect(exportPdfAction_, &QAction::triggered, this, &TextCompareDialog::promptExportPdf);
    QMenu* editMenu = menuBar->addMenu(text("编辑(E)"));
    addButtonAction(editMenu, text("主窗格编辑"), editButton_);
    undoEditAction_ = editMenu->addAction(text("撤销编辑 (Ctrl+Z)"));
    undoEditAction_->setObjectName(QStringLiteral("textUndoEditAction"));
    connect(undoEditAction_, &QAction::triggered, this, [this]() {
        if (!inlineEditing_) return;
        TextPreviewEdit* ed = focusedPreview();
        if (!ed) ed = leftPreview_;
        if (ed && ed->document()->isUndoAvailable()) {
            ed->undo();
            setInlineDirty();
            scheduleInlineRecompare();
        }
    });
    redoEditAction_ = editMenu->addAction(text("重做编辑 (Ctrl+Y)"));
    redoEditAction_->setObjectName(QStringLiteral("textRedoEditAction"));
    connect(redoEditAction_, &QAction::triggered, this, [this]() {
        if (!inlineEditing_) return;
        TextPreviewEdit* ed = focusedPreview();
        if (!ed) ed = leftPreview_;
        if (ed && ed->document()->isRedoAvailable()) {
            ed->redo();
            setInlineDirty();
            scheduleInlineRecompare();
        }
    });
    connect(editMenu, &QMenu::aboutToShow, this, [this]() {
        TextPreviewEdit* ed = focusedPreview();
        if (!ed) ed = leftPreview_;
        undoEditAction_->setEnabled(inlineEditing_ && ed && ed->document()->isUndoAvailable());
        redoEditAction_->setEnabled(inlineEditing_ && ed && ed->document()->isRedoAvailable());
        const bool canCopySel = !isComparisonRunning() && previewDocumentsLoaded_;
        if (copySelectionToRightAction_) copySelectionToRightAction_->setEnabled(canCopySel);
        if (copySelectionToLeftAction_) copySelectionToLeftAction_->setEnabled(canCopySel);
    });
    editMenu->addSeparator();
    editMenu->addAction(copyToRightAction_);
    editMenu->addAction(copyToLeftAction_);
    copySelectionToRightAction_ = editMenu->addAction(text("复制当前行/选区到右侧"));
    copySelectionToRightAction_->setObjectName(QStringLiteral("textCopySelectionToRightAction"));
    connect(copySelectionToRightAction_, &QAction::triggered, this,
            [this]() { copySelectedLinesInline(true); });
    copySelectionToLeftAction_ = editMenu->addAction(text("复制当前行/选区到左侧"));
    copySelectionToLeftAction_->setObjectName(QStringLiteral("textCopySelectionToLeftAction"));
    connect(copySelectionToLeftAction_, &QAction::triggered, this,
            [this]() { copySelectedLinesInline(false); });
    QAction* replaceMenuAct = editMenu->addAction(text("查找与替换 (Ctrl+H)..."));
    replaceMenuAct->setObjectName(QStringLiteral("textFindReplaceAction"));
    connect(replaceMenuAct, &QAction::triggered, this, [this]() { showFindBar(true); });
    editMenu->addSeparator();
    pasteLeftAction_ = editMenu->addAction(apptheme::icon(apptheme::IconId::Clipboard),
                                           text("粘贴剪贴板到左侧"));
    pasteLeftAction_->setObjectName(QStringLiteral("textPasteLeftAction"));
    pasteLeftAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+L")));
    pasteLeftAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    pasteLeftAction_->setToolTip(text("将系统剪贴板文本载入左侧窗格并即时比较"));
    pasteRightAction_ = editMenu->addAction(apptheme::icon(apptheme::IconId::Clipboard),
                                            text("粘贴剪贴板到右侧"));
    pasteRightAction_->setObjectName(QStringLiteral("textPasteRightAction"));
    pasteRightAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+R")));
    pasteRightAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    pasteRightAction_->setToolTip(text("将系统剪贴板文本载入右侧窗格并即时比较"));
    compareClipAction_ = editMenu->addAction(apptheme::icon(apptheme::IconId::Clipboard),
                                             text("与剪贴板比较"));
    compareClipAction_->setObjectName(QStringLiteral("textCompareClipboardAction"));
    compareClipAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+V")));
    compareClipAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    compareClipAction_->setToolTip(text("将剪贴板内容载入空白侧或当前焦点侧并立即比较"));
    connect(pasteLeftAction_, &QAction::triggered, this, [this]() { pasteClipboard(false); });
    connect(pasteRightAction_, &QAction::triggered, this, [this]() { pasteClipboard(true); });
    connect(compareClipAction_, &QAction::triggered, this, &TextCompareDialog::compareClipboard);
    editMenu->addSeparator();
    editMenu->addAction(alignWithAction_);
    editMenu->addAction(isolateLinesAction_);
    editMenu->addSeparator();
    editMenu->addAction(undoManualAlignmentAction_);
    editMenu->addAction(redoManualAlignmentAction_);
    editMenu->addAction(clearManualAlignmentsAction_);
    QMenu* searchMenu = menuBar->addMenu(text("搜索(R)"));
    searchMenu->addAction(nextDifferenceAction_);
    searchMenu->addAction(previousDifferenceAction_);
    prevInlineDiffAction_ = searchMenu->addAction(text("上一行内字符差异"));
    prevInlineDiffAction_->setObjectName(QStringLiteral("textPrevInlineDiffAction"));
    prevInlineDiffAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+Left")));
    prevInlineDiffAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    prevInlineDiffAction_->setEnabled(false);
    connect(prevInlineDiffAction_, &QAction::triggered, this, [this]() { stepInlineDifference(-1); });
    nextInlineDiffAction_ = searchMenu->addAction(text("下一行内字符差异"));
    nextInlineDiffAction_->setObjectName(QStringLiteral("textNextInlineDiffAction"));
    nextInlineDiffAction_->setShortcut(QKeySequence(QStringLiteral("Alt+Shift+Right")));
    nextInlineDiffAction_->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    nextInlineDiffAction_->setEnabled(false);
    connect(nextInlineDiffAction_, &QAction::triggered, this, [this]() { stepInlineDifference(1); });
    searchMenu->addSeparator();
    previousSectionAction_ = searchMenu->addAction(text("上一差异区段"));
    nextSectionAction_ = searchMenu->addAction(text("下一差异区段"));
    previousSectionAction_->setObjectName(previousDifferenceButton_->objectName() + QStringLiteral("MenuAction"));
    nextSectionAction_->setObjectName(nextDifferenceButton_->objectName() + QStringLiteral("MenuAction"));
    connect(previousSectionAction_, &QAction::changed, previousDifferenceButton_, [this]() {
        previousDifferenceButton_->setEnabled(previousSectionAction_->isEnabled());
    });
    connect(nextSectionAction_, &QAction::changed, nextDifferenceButton_, [this]() {
        nextDifferenceButton_->setEnabled(nextSectionAction_->isEnabled());
    });
    connect(previousDifferenceButton_, &QToolButton::clicked, previousSectionAction_, &QAction::trigger);
    connect(nextDifferenceButton_, &QToolButton::clicked, nextSectionAction_, &QAction::trigger);
    searchMenu->addSeparator();
    QMenu* toggleBookmarkMenu = searchMenu->addMenu(text("切换编号书签"));
    QMenu* goToBookmarkMenu = searchMenu->addMenu(text("转到编号书签"));
    for (int number = 0; number <= 9; ++number) {
        QAction* toggleAction = toggleBookmarkMenu->addAction(
            text("书签 %1").arg(number));
        toggleAction->setObjectName(
            QStringLiteral("textToggleBookmark%1Action").arg(number));
        toggleAction->setShortcut(QKeySequence(
            QStringLiteral("Ctrl+Shift+%1").arg(number)));
        toggleAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        toggleAction->setToolTip(
            text("在当前比较行切换编号书签 %1").arg(number));
        connect(toggleAction, &QAction::triggered, this,
                [this, number]() { toggleTextBookmark(number); });
        toggleBookmarkActions_.append(toggleAction);

        QAction* goToAction = goToBookmarkMenu->addAction(
            text("书签 %1").arg(number));
        goToAction->setObjectName(
            QStringLiteral("textGoToBookmark%1Action").arg(number));
        goToAction->setShortcut(QKeySequence(
            QStringLiteral("Ctrl+%1").arg(number)));
        goToAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        goToAction->setToolTip(
            text("转到编号书签 %1").arg(number));
        connect(goToAction, &QAction::triggered, this,
                [this, number]() { goToBookmark(number); });
        goToBookmarkActions_.append(goToAction);
    }
    searchMenu->addAction(clearBookmarksAction_);
    connect(clearBookmarksAction_, &QAction::triggered, this,
            [this]() { clearTextBookmarks(true); });
    QMenu* viewMenu = menuBar->addMenu(text("视图(V)"));
    const QList<QToolButton*> shellFilterButtons = {
        allFilterButton_, differencesFilterButton_, sameFilterButton_, contextFilterButton_};
    for (int i = 0; i < shellFilterButtons.size(); ++i) {
        auto* button = shellFilterButtons.at(i);
        auto* action = viewMenu->addAction(button->text());
        filterActions_[i] = action;
        action->setObjectName(button->objectName() + QStringLiteral("MenuAction"));
        action->setCheckable(true);
        action->setChecked(i == previewFilter_);
        action->setToolTip(button->toolTip());
        connect(action, &QAction::changed, button, [action, button]() {
            button->setEnabled(action->isEnabled());
            button->setChecked(action->isChecked());
        });
        connect(button, &QToolButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::triggered, this, [this, i]() { applyPreviewFilter(i); });
    }
    addButtonAction(viewMenu, text("差异列表"), differenceListButton_);
    viewMenu->addSeparator();
    QAction* visibleWhitespaceAction = viewMenu->addAction(text("可见空白字符"));
    visibleWhitespaceAction->setObjectName(
        QStringLiteral("textVisibleWhitespaceAction"));
    visibleWhitespaceAction->setCheckable(true);
    visibleWhitespaceAction->setChecked(false);
    visibleWhitespaceAction->setToolTip(text("显示或隐藏左右编辑窗中的空格和制表符"));
    connect(visibleWhitespaceAction, &QAction::toggled, this,
            [this](bool visible) {
        for (QPlainTextEdit* preview : {leftPreview_, rightPreview_}) {
            QTextOption option = preview->document()->defaultTextOption();
            QTextOption::Flags flags = option.flags();
            flags.setFlag(QTextOption::ShowTabsAndSpaces, visible);
            option.setFlags(flags);
            preview->document()->setDefaultTextOption(option);
        }
    });
    QAction* lineNumbersAction = viewMenu->addAction(text("行号"));
    lineNumbersAction->setObjectName(QStringLiteral("textLineNumbersAction"));
    lineNumbersAction->setCheckable(true);
    lineNumbersAction->setChecked(true);
    lineNumbersAction->setToolTip(text("显示或隐藏左右编辑窗的行号"));
    connect(lineNumbersAction, &QAction::toggled, this,
            [this](bool visible) {
        leftPreview_->setLineNumbers(visible);
        rightPreview_->setLineNumbers(visible);
    });
    QAction* syntaxHighlightingAction = viewMenu->addAction(text("语法高亮"));
    syntaxHighlightingAction->setObjectName(
        QStringLiteral("textSyntaxHighlightingAction"));
    syntaxHighlightingAction->setCheckable(true);
    syntaxHighlightingAction->setChecked(true);
    syntaxHighlightingAction->setToolTip(
        text("显示或隐藏轻量源码语法着色；当前不提供完整文件格式规则"));
    connect(syntaxHighlightingAction, &QAction::toggled, this,
            [this](bool enabled) {
        leftSyntaxHighlighter_->setHighlightingEnabled(enabled);
        rightSyntaxHighlighter_->setHighlightingEnabled(enabled);
    });
    QAction* wordWrapAction = viewMenu->addAction(text("自动换行"));
    wordWrapAction->setObjectName(QStringLiteral("textWordWrapAction"));
    wordWrapAction->setCheckable(true);
    wordWrapAction->setChecked(false);
    wordWrapAction->setToolTip(text("启用或禁用左右编辑窗中的长行换行"));
    connect(wordWrapAction, &QAction::toggled, this,
            [this](bool enabled) {
        const QPlainTextEdit::LineWrapMode mode = enabled
            ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap;
        leftPreview_->setLineWrapMode(mode);
        rightPreview_->setLineWrapMode(mode);
    });
    QAction* rulerAction = viewMenu->addAction(text("标尺"));
    rulerAction->setObjectName(QStringLiteral("textRulerAction"));
    rulerAction->setCheckable(true);
    rulerAction->setChecked(true);
    rulerAction->setToolTip(text("显示或隐藏左右编辑窗底部的行详情标尺"));
    connect(rulerAction, &QAction::toggled, this,
            [this](bool visible) {
        leftRulerWidget_->setVisible(visible);
        rightRulerWidget_->setVisible(visible);
    });
    QAction* thumbnailAction = viewMenu->addAction(text("缩略图"));
    thumbnailAction->setObjectName(QStringLiteral("textThumbnailAction"));
    thumbnailAction->setCheckable(true);
    thumbnailAction->setChecked(true);
    thumbnailAction->setToolTip(text("显示或隐藏编辑窗左侧的差异缩略图"));
    connect(thumbnailAction, &QAction::toggled,
            overview_, &QWidget::setVisible);
    QAction* textDetailsAction = viewMenu->addAction(text("文本详情"));
    textDetailsAction->setObjectName(QStringLiteral("textDetailsAction"));
    textDetailsAction->setCheckable(true);
    textDetailsAction->setChecked(false);
    textDetailsAction->setToolTip(text("显示或隐藏编辑窗底部的文本详情面板"));
    viewMenu->addAction(hexDetailsAction_);
    viewMenu->addAction(alignmentDetailsAction_);
    QAction* fileInfoAction = viewMenu->addAction(text("文件信息"));
    fileInfoAction->setObjectName(QStringLiteral("textFileInfoAction"));
    fileInfoAction->setCheckable(true);
    fileInfoAction->setChecked(true);
    fileInfoAction->setToolTip(text("显示或隐藏左右编辑窗顶部的文件信息"));
    QAction* toolbarAction = viewMenu->addAction(text("工具栏"));
    toolbarAction->setObjectName(QStringLiteral("textToolbarAction"));
    toolbarAction->setCheckable(true);
    toolbarAction->setChecked(true);
    toolbarAction->setToolTip(text("显示或隐藏文本比较工具栏"));
    const int menuBarHeight = embeddedMode ? 0 : menuBar->sizeHint().height();
    const int menuBarSpacing = topLayout->spacing();
    if (!embeddedMode) {
        menuBar->setFixedHeight(menuBarHeight);
        topArea->setFixedHeight(128 - menuBarHeight - menuBarSpacing);
    } else {
        menuBar->hide();
        titleBar_->hide();
        topArea->setMinimumHeight(0);
        topArea->setMaximumHeight(QWIDGETSIZE_MAX);
        topArea->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    }
    const int toolbarHeight = controls->sizeHint().height();
    const auto setTopHeight = [topArea, metadataPanel, controls,
                                      menuBarHeight, menuBarSpacing,
                                      toolbarHeight, embeddedMode, this]() {
        if (embeddedMode) {
            return;
        }
        const bool showMeta = !metadataPanel->isHidden();
        const bool showAdv = !advancedWidget_->isHidden();
        int baseHeight = showMeta ? 128 : 110;
        if (showAdv) {
            const int advH = qMax(54, advancedWidget_->sizeHint().height());
            baseHeight = (showMeta ? 128 : 110) + advH + 4;
        }
        topArea->setFixedHeight(baseHeight
                                - menuBarHeight - menuBarSpacing
                                - (controls->isHidden() ? toolbarHeight : 0));
    };
    connect(fileInfoAction, &QAction::toggled, this,
            [metadataPanel, setTopHeight](bool visible) {
        metadataPanel->setVisible(visible);
        setTopHeight();
    });
    connect(toolbarAction, &QAction::toggled, this,
            [controls, setTopHeight](bool visible) {
        controls->setVisible(visible);
        setTopHeight();
    });
    metadataPanel->setVisible(fileInfoAction->isChecked());
    setTopHeight();
    QMenu* toolsMenu = menuBar->addMenu(text("工具(T)"));
    addButtonAction(toolsMenu, text("高级规则"), advancedButton_);
    if (appMenus.settings) toolsMenu->addAction(appMenus.settings);
    QMenu* helpMenu = menuBar->addMenu(text("帮助(H)"));
    QAction* helpAction = helpMenu->addAction(text("文本比较说明"));
    helpMenu->addActions(appMenus.help);
    connect(helpAction, &QAction::triggered, this, [this]() {
        QMessageBox::information(
            this, text("文本比较说明"),
            text("左右正文同步滚动；差异概览可点击跳转；F7/F8 定位上一差异区段或下一差异区段。"));
    });
    connect(hexDetailsAction_, &QAction::toggled, this, [this]() {
        setLineDetails(currentDifference_);
    });
    connect(alignmentDetailsAction_, &QAction::toggled, this, [this]() {
        setLineDetails(currentDifference_);
    });
    topArea->addExtension(metadataPanel);
    topArea->addExtension(sessionAdvancedRow);

    QFrame* detailArea = new QFrame(this);
    detailArea_ = detailArea;
    detailArea->setObjectName(QStringLiteral("textDetailArea"));
    detailArea->setFrameShape(QFrame::StyledPanel);
    detailArea->setFixedHeight(104);
    connect(textDetailsAction, &QAction::toggled,
            detailArea, &QWidget::setVisible);
    detailArea->setVisible(textDetailsAction->isChecked());
    QVBoxLayout* detailLayout = new QVBoxLayout(detailArea);
    detailLayout->setContentsMargins(0, 2, 0, 2);
    detailLayout->setSpacing(1);
    QHBoxLayout* detailHeaderLayout = new QHBoxLayout;
    detailHeaderLayout->setContentsMargins(0, 0, 0, 0);
    detailHeaderLayout->setSpacing(8);
    detailHeaderLayout->addWidget(differencePositionLabel_);
    detailHeaderLayout->addWidget(differenceDetailLabel_, 1);
    prevInlineDiffButton_ = new QToolButton(detailArea);
    prevInlineDiffButton_->setObjectName(QStringLiteral("textPrevInlineDiffButton"));
    prevInlineDiffButton_->setText(text("◀ 行内"));
    prevInlineDiffButton_->setAutoRaise(true);
    prevInlineDiffButton_->setToolTip(text("跳转到当前行的上一处字符差异 (Alt+Shift+Left)"));
    prevInlineDiffButton_->setEnabled(false);
    prevInlineDiffButton_->hide();
    inlineDiffPosLabel_ = new QLabel(text("行内 0 / 0"), detailArea);
    inlineDiffPosLabel_->setObjectName(QStringLiteral("textInlineDiffPosLabel"));
    inlineDiffPosLabel_->hide();
    nextInlineDiffButton_ = new QToolButton(detailArea);
    nextInlineDiffButton_->setObjectName(QStringLiteral("textNextInlineDiffButton"));
    nextInlineDiffButton_->setText(text("行内 ▶"));
    nextInlineDiffButton_->setAutoRaise(true);
    nextInlineDiffButton_->setToolTip(text("跳转到当前行的下一处字符差异 (Alt+Shift+Right)"));
    nextInlineDiffButton_->setEnabled(false);
    nextInlineDiffButton_->hide();
    connect(prevInlineDiffButton_, &QToolButton::clicked, this, [this]() { stepInlineDifference(-1); });
    connect(nextInlineDiffButton_, &QToolButton::clicked, this, [this]() { stepInlineDifference(1); });
    detailHeaderLayout->addWidget(prevInlineDiffButton_);
    detailHeaderLayout->addWidget(inlineDiffPosLabel_);
    detailHeaderLayout->addWidget(nextInlineDiffButton_);
    detailLayout->addLayout(detailHeaderLayout);
    QVBoxLayout* lineDetailLayout = new QVBoxLayout;
    lineDetailLayout->setContentsMargins(0, 0, 0, 0);
    lineDetailLayout->setSpacing(0);
    lineDetailLayout->addWidget(leftLineDetailLabel_);
    lineDetailLayout->addWidget(rightLineDetailLabel_);
    detailLayout->addLayout(lineDetailLayout);
    detailAlignView_ = new QPlainTextEdit(detailArea);
    detailAlignView_->setObjectName(QStringLiteral("textDetailAlignView"));
    detailAlignView_->setReadOnly(true);
    detailAlignView_->setLineWrapMode(QPlainTextEdit::NoWrap);
    detailAlignView_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    detailAlignView_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    detailAlignView_->setFont(apptheme::monoFont(9));
    detailAlignView_->setFixedHeight(48);
    detailAlignView_->setFrameShape(QFrame::NoFrame);
    detailLayout->addWidget(detailAlignView_);

    structuredBadgeLabel_ = new QLabel(this);
    structuredBadgeLabel_->setObjectName(QStringLiteral("textStructuredBadge"));
    structuredBadgeLabel_->setProperty("statusPill", true);
    structuredBadgeLabel_->hide();
    sessionStatusBar->addIndicator(statusIconLabel_, true);
    sessionStatusBar->addIndicator(comparisonStateLabel_);
    sessionStatusBar->addIndicator(structuredBadgeLabel_);
    sessionStatusBar->addIndicator(editModeLabel_);
    sessionStatusBar->addIndicator(encodingLabel_);
    sessionStatusBar->addIndicator(loadTimeLabel_);
    progressBar_->setMaximumWidth(180);

    QTabBar* sessionTabs = workflowux::createTitle(
        this, text("文本比较"));

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    if (!embeddedMode) {
        layout->addWidget(titleBar_);
    }
    auto* shell = new workflowux::CompareShell(
        topArea, sessionContent, sessionStatusBar, this, detailArea);
    auto* shellLayout = static_cast<QVBoxLayout*>(shell->layout());
    shellLayout->insertWidget(0, sessionTabs);
    if (!embeddedMode) {
        shellLayout->insertSpacing(0, menuBarSpacing);
    } else {
        sessionTabs->hide();
    }
    shellLayout->insertWidget(0, menuBar);
    recompareAction_->setParent(shell);
    cancelAction_->setParent(shell);
    swapAction_->setParent(shell);
    for (QAction* action : filterActions_) action->setParent(shell);
    previousSectionAction_->setParent(shell);
    nextSectionAction_->setParent(shell);
    previousDifferenceAction_->setParent(shell);
    nextDifferenceAction_->setParent(shell);
    layout->addWidget(shell, 1);
    statusLabel_->setWordWrap(true);

    connect(leftButton_, &QPushButton::clicked, this, &TextCompareDialog::browseLeft);
    connect(rightButton_, &QPushButton::clicked, this, &TextCompareDialog::browseRight);
    if (QLineEdit* le = leftEdit_->lineEdit()) {
        connect(le, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    if (QLineEdit* re = rightEdit_->lineEdit()) {
        connect(re, &QLineEdit::returnPressed, this, [this]() {
            if (!inputPath(false).isEmpty() && !inputPath(true).isEmpty()) recompare();
        });
    }
    connect(homeButton_, &QToolButton::clicked, this, &TextCompareDialog::close);
    connect(startButton_, &QToolButton::clicked, recompareAction_, &QAction::trigger);
    connect(cancelButton_, &QPushButton::clicked, cancelAction_, &QAction::trigger);
    connect(exportButton_, &QPushButton::clicked, this, &TextCompareDialog::exportReport);
    connect(editButton_, &QPushButton::clicked, this, &TextCompareDialog::openEditor);
    connect(leftSaveButton_, &QToolButton::clicked,
            this, &TextCompareDialog::saveInlineLeft);
    connect(rightSaveButton_, &QToolButton::clicked,
            this, &TextCompareDialog::saveInlineRight);
    connect(inlineRecompareTimer_, &QTimer::timeout,
            this, &TextCompareDialog::recompareInlineText);
    connect(leftPreview_, &QPlainTextEdit::textChanged,
            this, &TextCompareDialog::scheduleInlineRecompare);
    connect(rightPreview_, &QPlainTextEdit::textChanged,
            this, &TextCompareDialog::scheduleInlineRecompare);
    connect(leftPreview_->document(), &QTextDocument::modificationChanged,
            this, [this](bool) { setInlineDirty(); });
    connect(rightPreview_->document(), &QTextDocument::modificationChanged,
            this, [this](bool) { setInlineDirty(); });
    connect(copyToRightAction_, &QAction::triggered,
            this, [this]() { openSectionEditor(true); });
    connect(copyToLeftAction_, &QAction::triggered,
            this, [this]() { openSectionEditor(false); });
    connect(alignWithAction_, &QAction::triggered,
            this, &TextCompareDialog::beginManualAlignment);
    connect(isolateLinesAction_, &QAction::triggered,
            this, &TextCompareDialog::isolateSelectedLines);
    connect(undoManualAlignmentAction_, &QAction::triggered,
            this, &TextCompareDialog::undoManualAlignment);
    connect(redoManualAlignmentAction_, &QAction::triggered,
            this, &TextCompareDialog::redoManualAlignment);
    connect(clearManualAlignmentsAction_, &QAction::triggered,
            this, &TextCompareDialog::clearAlignAll);
    leftPreview_->setAlignHandler(
        [this](quint64 line) { return completeManualAlignment(true, line); });
    rightPreview_->setAlignHandler(
        [this](quint64 line) { return completeManualAlignment(false, line); });
    connect(previousDifferenceAction_, &QAction::triggered, this, [this]() {
        if (differences_.isEmpty()) return;
        int row = currentDifference_ > 0 ? currentDifference_ - 1 : differences_.size() - 1;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(nextDifferenceAction_, &QAction::triggered, this, [this]() {
        if (differences_.isEmpty()) return;
        int row = currentDifference_ >= 0 ? currentDifference_ + 1 : 0;
        if (row >= differences_.size()) row = 0;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    leftPreview_->setCopyHandler([this](int row) {
        if (row >= 0 && row < differences_.size()) {
            showDifferencePreview(row);
        }
        openSectionEditor(true);
    });
    rightPreview_->setCopyHandler([this](int row) {
        if (row >= 0 && row < differences_.size()) {
            showDifferencePreview(row);
        }
        openSectionEditor(false);
    });
    connect(swapAction_, &QAction::triggered, this, [this]() {
        if (inlineEditing_) {
            if (isComparisonRunning()) return;
            applyingInlineDocument_ = true;
            const QString leftText = leftPreview_->toPlainText();
            const QString rightText = rightPreview_->toPlainText();
            const bool leftMod = leftPreview_->document()->isModified();
            const bool rightMod = rightPreview_->document()->isModified();
            std::swap(inlineLeftSnapshot_, inlineRightSnapshot_);
            std::swap(comparedLeftPath_, comparedRightPath_);
            const QString leftPath = pathText(leftEdit_);
            setPathText(leftEdit_, pathText(rightEdit_));
            setPathText(rightEdit_, leftPath);
            leftPreview_->setPlainText(rightText);
            rightPreview_->setPlainText(leftText);
            leftPreview_->document()->setModified(rightMod);
            rightPreview_->document()->setModified(leftMod);
            applyingInlineDocument_ = false;
            const QString leftMeta = leftMetadataLabel_->text();
            leftMetadataLabel_->setText(rightMetadataLabel_->text());
            rightMetadataLabel_->setText(leftMeta);
            encodingLabel_->setText(encodingCapsuleText(pathText(leftEdit_), pathText(rightEdit_)));
            recompareInlineText();
            return;
        }
        const QString leftPath = pathText(leftEdit_);
        setPathText(leftEdit_, pathText(rightEdit_));
        setPathText(rightEdit_, leftPath);
        rememberCurrentPaths();
        leftMetadataLabel_->setText(fileMetadataText(pathText(leftEdit_)));
        rightMetadataLabel_->setText(fileMetadataText(pathText(rightEdit_)));
        encodingLabel_->setText(encodingCapsuleText(pathText(leftEdit_), pathText(rightEdit_)));
        if (comparisonAvailable_) {
            startCompare();
        }
    });
    connect(ignoreWhitespaceCheck_, &QCheckBox::toggled, this, [this](bool) {
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(ignoreCaseCheck_, &QCheckBox::toggled, this, [this](bool) {
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    const auto sectionStartForRow = [this](int row) {
        row = qBound(0, row, differences_.size() - 1);
        while (row > 0
               && differenceBlockA_.value(row, -1)
                   == differenceBlockA_.value(row - 1, -1) + 1
               && differenceBlockB_.value(row, -1)
                   == differenceBlockB_.value(row - 1, -1) + 1) {
            --row;
        }
        return row;
    };
    connect(previousSectionAction_, &QAction::triggered, this, [this, sectionStartForRow]() {
        if (differences_.isEmpty()) return;
        const QPair<int, int> section = currentDifferenceSection();
        int row = section.first > 0 ? section.first - 1 : differences_.size() - 1;
        row = sectionStartForRow(row);
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(nextSectionAction_, &QAction::triggered, this, [this]() {
        if (differences_.isEmpty()) return;
        const QPair<int, int> section = currentDifferenceSection();
        int row = section.first < 0 ? 0 : section.first + section.second;
        if (row >= differences_.size()) row = 0;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(differenceListButton_, &QPushButton::toggled, this, [this](bool visible) {
        table_->setVisible(visible);
        differenceListButton_->setText(visible ? text("隐藏差异列表") : text("显示差异列表"));
    });
    connect(advancedButton_, &QToolButton::toggled, this,
            [this, setTopHeight](bool visible) {
        advancedWidget_->setVisible(visible);
        if (QWidget* advancedRow = advancedWidget_->parentWidget()) {
            advancedRow->setVisible(visible);
        }
        setTopHeight();
    });
    connect(leftEdit_->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
        rememberPath(leftEdit_, pathText(leftEdit_));
        leftEdit_->lineEdit()->setCursorPosition(0);
        leftMetadataLabel_->setText(fileMetadataText(pathText(leftEdit_)));
    });
    connect(rightEdit_->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
        rememberPath(rightEdit_, pathText(rightEdit_));
        rightEdit_->lineEdit()->setCursorPosition(0);
        rightMetadataLabel_->setText(fileMetadataText(pathText(rightEdit_)));
    });
    connect(leftEdit_, &QComboBox::activated, this, [this](int) {
        rememberPath(leftEdit_, pathText(leftEdit_));
        leftEdit_->lineEdit()->setCursorPosition(0);
        leftMetadataLabel_->setText(fileMetadataText(pathText(leftEdit_)));
    });
    connect(rightEdit_, &QComboBox::activated, this, [this](int) {
        rememberPath(rightEdit_, pathText(rightEdit_));
        rightEdit_->lineEdit()->setCursorPosition(0);
        rightMetadataLabel_->setText(fileMetadataText(pathText(rightEdit_)));
    });
    connect(leftEdit_, &QComboBox::currentTextChanged, this,
            [this](const QString&) {
        clearTextBookmarks(false);
        clearAlign();
        emit sessionStateChanged();
    });
    connect(rightEdit_, &QComboBox::currentTextChanged, this,
            [this](const QString&) {
        clearTextBookmarks(false);
        clearAlign();
        emit sessionStateChanged();
    });
    connect(ignoreWhitespaceCheck_, &QCheckBox::toggled, this,
            [this](bool) { emit sessionStateChanged(); });
    connect(ignoreCaseCheck_, &QCheckBox::toggled, this,
            [this](bool) { emit sessionStateChanged(); });
    connect(structuredFormatCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
        emit sessionStateChanged();
        if (isComparisonRunning()) return;
        if (inlineEditing_ && !applyingInlineDocument_) {
            recompareInlineText();
        } else if (comparisonAvailable_) {
            startCompare();
        }
    });
    connect(alignModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) {
        const auto mode = static_cast<textcompare::AlignMode>(
            alignModeCombo_->currentData().toInt());
        closenessCheck_->setEnabled(!isComparisonRunning() && mode == textcompare::AlignMode::Standard);
        skewSpin_->setEnabled(!isComparisonRunning() && mode != textcompare::AlignMode::Unaligned);
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(skewSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(closenessCheck_, &QCheckBox::toggled, this, [this](bool) {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(neverAlignCheck_, &QCheckBox::toggled, this, [this](bool) {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    for (QCheckBox* ruleCheck : {ignoreLeadWsCheck_, ignoreInnerWsCheck_, ignoreTrailWsCheck_,
                                 compareEolCheck_, ignoreCommentsCheck_, orphansImportantCheck_}) {
        connect(ruleCheck, &QCheckBox::toggled, this, [this](bool) {
            emit sessionStateChanged();
            if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
        });
    }
    connect(ignoreRegexEdit_, &QLineEdit::editingFinished, this, [this]() {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(replacementRulesEdit_, &QLineEdit::editingFinished, this, [this]() {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(detectMovedCheck_, &QCheckBox::toggled, this, [this](bool) {
        emit sessionStateChanged();
        if (inlineEditing_ && !applyingInlineDocument_) recompareInlineText();
    });
    connect(minorDifferencesButton_, &QToolButton::toggled, this, [this](bool) {
        emit sessionStateChanged();
        if (isComparisonRunning()) return;
        if (inlineEditing_ && !applyingInlineDocument_) {
            recompareInlineText();
        } else if (comparisonAvailable_) {
            startCompare();
        }
    });
    connect(maxDifferencesSpin_, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this](int) { emit sessionStateChanged(); });
    connect(stopAtMaxCheck_, &QCheckBox::toggled, this,
            [this](bool) { emit sessionStateChanged(); });
    connect(leftPreview_, &QPlainTextEdit::cursorPositionChanged,
            this, [this]() {
        syncBookmarks();
        syncAlign();
    });
    connect(rightPreview_, &QPlainTextEdit::cursorPositionChanged,
            this, [this]() {
        syncBookmarks();
        syncAlign();
    });
    const std::function<void(int)> expandFilteredLines = [this](int blockNumber) {
        const bool leftExpanded = leftPreview_->expandFoldAt(blockNumber);
        const bool rightExpanded = rightPreview_->expandFoldAt(blockNumber);
        if (leftExpanded || rightExpanded) {
            gutter_->update();
            updateOverviewViewport();
        }
    };
    leftPreview_->setFoldHandler(expandFilteredLines);
    rightPreview_->setFoldHandler(expandFilteredLines);
    gutter_->setCopyHandler([this](int row, bool leftToRight) {
        if (row >= 0 && row < differences_.size()) {
            table_->selectRow(row);
            showDifferencePreview(row);
        }
        applyHunkInline(row, leftToRight);
    });
    connect(overview_, &DiffOverviewWidget::differenceActivated, this, [this](int row) {
        if (row < 0 || row >= differences_.size()) return;
        table_->selectRow(row);
        showDifferencePreview(row);
    });
    connect(overview_, &DiffOverviewWidget::logicalOffsetActivated,
            this, [this](quint64 logicalOffset) {
        if (overviewUsesPreviewLines_ && previewDocumentsLoaded_) {
            const quint64 totalLines = static_cast<quint64>((std::max)(
                leftPreview_->document()->blockCount(),
                rightPreview_->document()->blockCount()));
            if (totalLines == 0) return;
            const int maximum = leftPreview_->verticalScrollBar()->maximum();
            leftPreview_->verticalScrollBar()->setValue(static_cast<int>(
                logicalOffset * static_cast<quint64>(maximum) / totalLines));
            return;
        }
        const qint64 leftSize = (std::max)(qint64(0), QFileInfo(comparedLeftPath_).size());
        const qint64 rightSize = (std::max)(qint64(0), QFileInfo(comparedRightPath_).size());
        const quint64 totalBytes = static_cast<quint64>((std::max)(leftSize, rightSize));
        if (totalBytes == 0) return;
        const int maximum = leftPreview_->verticalScrollBar()->maximum();
        leftPreview_->verticalScrollBar()->setValue(static_cast<int>(
            logicalOffset * static_cast<quint64>(maximum) / totalBytes));
    });
    connect(table_, &QTableView::doubleClicked, this, [this](const QModelIndex& index) {
        openSelectedOffset(index.row(), index.column());
    });
    connect(table_, &QTableView::clicked, this, [this](const QModelIndex& index) {
        showDifferencePreview(index.row());
    });
    connect(leftPreview_->verticalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        const int sourceMaximum = leftPreview_->verticalScrollBar()->maximum();
        const int targetMaximum = rightPreview_->verticalScrollBar()->maximum();
        rightPreview_->verticalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        synchronizingPreviewScroll_ = false;
        gutter_->refreshLayout();
        updateOverviewViewport();
        leftPreview_->placeCopy();
        rightPreview_->placeCopy();
    });
    connect(rightPreview_->verticalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        const int sourceMaximum = rightPreview_->verticalScrollBar()->maximum();
        const int targetMaximum = leftPreview_->verticalScrollBar()->maximum();
        leftPreview_->verticalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        synchronizingPreviewScroll_ = false;
        gutter_->refreshLayout();
        updateOverviewViewport();
        leftPreview_->placeCopy();
        rightPreview_->placeCopy();
    });
    connect(leftPreview_->horizontalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        const int sourceMaximum = leftPreview_->horizontalScrollBar()->maximum();
        const int targetMaximum = rightPreview_->horizontalScrollBar()->maximum();
        rightPreview_->horizontalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        synchronizingPreviewScroll_ = false;
    });
    connect(rightPreview_->horizontalScrollBar(), &QScrollBar::valueChanged,
            this, [this](int value) {
        if (!previewDocumentsLoaded_ || synchronizingPreviewScroll_) return;
        synchronizingPreviewScroll_ = true;
        const int sourceMaximum = rightPreview_->horizontalScrollBar()->maximum();
        const int targetMaximum = leftPreview_->horizontalScrollBar()->maximum();
        leftPreview_->horizontalScrollBar()->setValue(
            sourceMaximum == 0 ? 0 : static_cast<int>((static_cast<qint64>(value) * targetMaximum) / sourceMaximum));
        synchronizingPreviewScroll_ = false;
    });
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
    setRunning(false);
    workflowux::embedShell(this);
}

TextCompareDialog::~TextCompareDialog()
{
    if (compareTaskHost_) {
        compareTaskHost_->cancelAndWait();
    }
}

