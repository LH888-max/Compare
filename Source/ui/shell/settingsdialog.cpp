#include "settingsdialog.h"
#include "settingsintegrationpage.h"

#include "apptheme.h"
#include "colorswatchwidget.h"
#include "formatregistry.h"
#include "preferencesbus.h"
#include "sessiondefaults.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFontDatabase>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QSlider>
#include <QStackedWidget>
#include <QStyle>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextDocument>
#include <QVBoxLayout>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QFrame* makeCard(const QString& title, QWidget* parent, QVBoxLayout** outLayout)
{
    QFrame* card = new QFrame(parent);
    card->setProperty("surfacePane", true);
    QVBoxLayout* layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);
    if (!title.isEmpty()) {
        QLabel* header = new QLabel(title, card);
        header->setProperty("paneHeader", true);
        layout->addWidget(header);
        QFrame* divider = new QFrame(card);
        divider->setFrameShape(QFrame::HLine);
        divider->setFrameShadow(QFrame::Plain);
        layout->addWidget(divider);
    }
    if (outLayout) *outLayout = layout;
    return card;
}

QScrollArea* wrapPageInScrollArea(QWidget* content, QWidget* parent)
{
    QScrollArea* scroll = new QScrollArea(parent);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setProperty("borderlessScroll", true);
    scroll->setWidget(content);
    return scroll;
}

QWidget* shortcutCard(const QString& title,
                      const QVector<QPair<QString, QString>>& rows,
                      QWidget* parent)
{
    QVBoxLayout* cardLayout = nullptr;
    QFrame* card = makeCard(title, parent, &cardLayout);
    QGridLayout* grid = new QGridLayout();
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(8);
    for (int i = 0; i < rows.size(); ++i) {
        QLabel* keyCap = new QLabel(rows.at(i).first, card);
        keyCap->setProperty("role", QStringLiteral("keyCap"));
        keyCap->setFont(apptheme::monoFont(9));
        QLabel* desc = new QLabel(rows.at(i).second, card);
        desc->setWordWrap(true);
        grid->addWidget(keyCap, i, 0, Qt::AlignLeft | Qt::AlignVCenter);
        grid->addWidget(desc, i, 1, Qt::AlignLeft | Qt::AlignVCenter);
    }
    grid->setColumnStretch(1, 1);
    cardLayout->addLayout(grid);
    return card;
}

} // namespace

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent),
      navList_(new QListWidget(this)),
      pageStack_(new QStackedWidget(this)),
      themeCombo_(new QComboBox(this)),
      accentCombo_(new QComboBox(this)),
      startupCombo_(new QComboBox(this)),
      monoFamilyCombo_(new QComboBox(this)),
      monoSizeSlider_(new QSlider(Qt::Horizontal, this)),
      monoSizeLabel_(new QLabel(this)),
      fontPreview_(new QPlainTextEdit(this))
{
    setObjectName(QStringLiteral("settingsDialog"));
    setProperty("bfcThemeAware", true);
    setWindowTitle(text("设置"));
    resize(960, 580);
    setMinimumSize(760, 480);
    setAttribute(Qt::WA_DeleteOnClose);

    navList_->setObjectName(QStringLiteral("settingsNav"));
    navList_->setFixedWidth(192);
    navList_->setFrameShape(QFrame::NoFrame);
    navList_->setIconSize(QSize(16, 16));
    navList_->setSpacing(3);
    pageStack_->setObjectName(QStringLiteral("settingsPages"));

    const auto addNav = [this](const QString& label, apptheme::IconId icon, QWidget* page) {
        QListWidgetItem* item = new QListWidgetItem(apptheme::icon(icon), label, navList_);
        item->setSizeHint(QSize(0, 34));
        navList_->addItem(item);
        pageStack_->addWidget(wrapPageInScrollArea(page, pageStack_));
    };

    // 1. 外观与主题
    QWidget* appearancePage = new QWidget(this);
    appearancePage->setObjectName(QStringLiteral("settingsAppearancePage"));
    QVBoxLayout* appearanceLayout = new QVBoxLayout(appearancePage);
    appearanceLayout->setContentsMargins(16, 12, 16, 12);
    appearanceLayout->setSpacing(12);

    QVBoxLayout* themeCardLayout = nullptr;
    QFrame* themeCard = makeCard(text("外观与主题"), appearancePage, &themeCardLayout);
    themeCard->setObjectName(QStringLiteral("settingsThemeCard"));
    QFormLayout* themeForm = new QFormLayout();
    themeForm->setSpacing(10);

    themeCombo_->setObjectName(QStringLiteral("settingsThemeMode"));
    themeCombo_->addItem(text("跟随 Windows 系统（自动）"), QStringLiteral("system"));
    themeCombo_->addItem(text("现代浅色"), QStringLiteral("light"));
    themeCombo_->addItem(text("现代深色"), QStringLiteral("dark"));
    const int modeIndex = themeCombo_->findData(apptheme::modeKey(apptheme::currentMode()));
    themeCombo_->setCurrentIndex(modeIndex >= 0 ? modeIndex : 0);
    themeCombo_->setAccessibleName(text("界面主题模式"));
    themeCombo_->setToolTip(text("切换浅色、深色或跟随系统主题，保存后立即生效。"));
    themeForm->addRow(text("主题模式："), themeCombo_);

    accentCombo_->setObjectName(QStringLiteral("settingsAccentMode"));
    accentCombo_->addItem(text("品牌湛蓝（默认）"), QStringLiteral("brand"));
    accentCombo_->addItem(text("跟随 Windows 系统强调色"), QStringLiteral("system"));
    const int accentIndex = accentCombo_->findData(
        apptheme::accentModeKey(apptheme::currentAccentMode()));
    accentCombo_->setCurrentIndex(accentIndex >= 0 ? accentIndex : 0);
    accentCombo_->setAccessibleName(text("强调色模式"));
    accentCombo_->setToolTip(text("选择品牌湛蓝或跟随 Windows 11 系统强调色。"));
    themeForm->addRow(text("强调色："), accentCombo_);

    smoothScrollCheck_ = new QCheckBox(text("启用 60/120Hz 平滑滚动与 F7/F8 差异缓动跳转"), themeCard);
    smoothScrollCheck_->setObjectName(QStringLiteral("settingsSmoothScroll"));
    smoothScrollCheck_->setChecked(apptheme::smoothScrolling());
    smoothScrollCheck_->setToolTip(text("开启后滚轮滚动与差异跳转使用平滑缓动动画；关闭后立即定位。"));
    themeForm->addRow(text("滚动手感："), smoothScrollCheck_);
    themeCardLayout->addLayout(themeForm);
    appearanceLayout->addWidget(themeCard);

    // Diff Color Palette Card (theme-isolated Light & Dark slots)
    QVBoxLayout* paletteCardLayout = nullptr;
    QFrame* paletteCard = makeCard(text("差异调色盘（按浅/深主题独立保存）"), appearancePage, &paletteCardLayout);
    paletteCard->setObjectName(QStringLiteral("settingsDiffPaletteCard"));
    QGridLayout* paletteGrid = new QGridLayout();
    paletteGrid->setHorizontalSpacing(12);
    paletteGrid->setVerticalSpacing(8);
    const QVector<QPair<apptheme::DiffColorRole, QString>> paletteRoles = {
        {apptheme::DiffColorRole::Equal, text("相同项")},
        {apptheme::DiffColorRole::Different, text("差异项")},
        {apptheme::DiffColorRole::LeftOnly, text("仅左侧 / 左侧较新")},
        {apptheme::DiffColorRole::RightOnly, text("仅右侧 / 右侧较新")},
        {apptheme::DiffColorRole::Conflict, text("冲突项")},
        {apptheme::DiffColorRole::MinorDiff, text("次要差异")}
    };
    for (int i = 0; i < paletteRoles.size(); ++i) {
        pendingDiffColorsLight_.append(apptheme::diffColor(paletteRoles.at(i).first, false));
        pendingDiffColorsDark_.append(apptheme::diffColor(paletteRoles.at(i).first, true));
        QLabel* lbl = new QLabel(paletteRoles.at(i).second, paletteCard);
        QWidget* swatchCell = new QWidget(paletteCard);
        QHBoxLayout* swatchRow = new QHBoxLayout(swatchCell);
        swatchRow->setContentsMargins(0, 0, 0, 0);
        swatchRow->setSpacing(6);
        auto* preview = new ColorSwatchWidget(swatchCell);
        preview->setObjectName(QStringLiteral("settingsDiffColorPreview_%1").arg(i));
        preview->setFixedSize(28, 22);
        preview->setCornerRadius(5.0);
        preview->setCursor(Qt::PointingHandCursor);
        preview->setToolTip(text("点击选择差异高亮色"));
        preview->installEventFilter(this);
        QPushButton* sw = new QPushButton(swatchCell);
        sw->setObjectName(QStringLiteral("settingsDiffColor_%1").arg(i));
        sw->setProperty("hexSwatch", true);
        sw->setToolTip(text("点击选择差异高亮色"));
        connect(sw, &QPushButton::clicked, this, [this, i]() { openPalettePicker(i); });
        swatchRow->addWidget(preview);
        swatchRow->addWidget(sw);
        paletteColorPreviews_.append(preview);
        paletteSwatches_.append(sw);
        const int r = i / 2;
        const int c = (i % 2) * 2;
        paletteGrid->addWidget(lbl, r, c);
        paletteGrid->addWidget(swatchCell, r, c + 1);
    }
    refreshPaletteSwatches();
    connect(themeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { refreshPaletteSwatches(); });
    paletteCardLayout->addLayout(paletteGrid);
    QPushButton* resetPaletteBtn = new QPushButton(text("恢复默认调色盘"), paletteCard);
    resetPaletteBtn->setObjectName(QStringLiteral("settingsResetPaletteButton"));
    connect(resetPaletteBtn, &QPushButton::clicked, this, [this, paletteRoles]() {
        const bool dark = previewPaletteDark();
        QVector<QColor>& bucket = dark ? pendingDiffColorsDark_ : pendingDiffColorsLight_;
        for (int i = 0; i < paletteRoles.size() && i < bucket.size(); ++i) {
            bucket[i] = apptheme::defaultDiffColor(paletteRoles.at(i).first, dark);
        }
        if (dark) paletteDirtyDark_ = true;
        else paletteDirtyLight_ = true;
        refreshPaletteSwatches();
    });
    QHBoxLayout* palResetRow = new QHBoxLayout;
    palResetRow->addStretch(1);
    palResetRow->addWidget(resetPaletteBtn);
    paletteCardLayout->addLayout(palResetRow);
    appearanceLayout->addWidget(paletteCard);

    appearanceLayout->addStretch(1);
    addNav(text("外观与主题"), apptheme::IconId::Sun, appearancePage);

    // 2. 对比字体与视口
    QWidget* fontPage = new QWidget(this);
    fontPage->setObjectName(QStringLiteral("settingsFontPage"));
    QVBoxLayout* fontLayout = new QVBoxLayout(fontPage);
    fontLayout->setContentsMargins(16, 12, 16, 12);
    fontLayout->setSpacing(12);

    QVBoxLayout* fontCardLayout = nullptr;
    QFrame* fontCard = makeCard(text("等宽对比字体与字号"), fontPage, &fontCardLayout);
    QFormLayout* fontForm = new QFormLayout();
    fontForm->setSpacing(10);

    monoFamilyCombo_->setObjectName(QStringLiteral("settingsMonoFamily"));
    monoFamilyCombo_->addItem(text("自动推荐（Cascadia Mono 优先）"), QString());
    const QStringList allFamilies = QFontDatabase::families();
    const QStringList preferred = {
        QStringLiteral("Cascadia Mono"),
        QStringLiteral("JetBrains Mono"),
        QStringLiteral("Consolas"),
        QStringLiteral("Sarasa Mono SC"),
        QStringLiteral("Fira Code"),
        QStringLiteral("Courier New")
    };
    QSet<QString> addedLower;
    for (const QString& fam : preferred) {
        if (allFamilies.contains(fam, Qt::CaseInsensitive)) {
            monoFamilyCombo_->addItem(fam, fam);
            addedLower.insert(fam.toLower());
        }
    }
    QStringList extraFixed;
    for (const QString& fam : allFamilies) {
        if (fam.startsWith(QLatin1Char('@')) || addedLower.contains(fam.toLower())) {
            continue;
        }
        if (QFontDatabase::isFixedPitch(fam)) {
            extraFixed.append(fam);
            addedLower.insert(fam.toLower());
        }
    }
    extraFixed.sort(Qt::CaseInsensitive);
    for (const QString& fam : extraFixed) {
        monoFamilyCombo_->addItem(fam, fam);
    }
    const QString savedFam = apptheme::monoFontFamily();
    if (!savedFam.isEmpty() && monoFamilyCombo_->findData(savedFam) < 0) {
        monoFamilyCombo_->addItem(savedFam, savedFam);
    }
    const int famIdx = monoFamilyCombo_->findData(savedFam);
    monoFamilyCombo_->setCurrentIndex(famIdx >= 0 ? famIdx : 0);
    monoFamilyCombo_->setAccessibleName(text("等宽字体族"));
    fontForm->addRow(text("等宽字体："), monoFamilyCombo_);

    QHBoxLayout* sizeRow = new QHBoxLayout();
    monoSizeSlider_->setObjectName(QStringLiteral("settingsMonoSize"));
    monoSizeSlider_->setRange(8, 24);
    monoSizeSlider_->setValue(apptheme::monoFontSize());
    monoSizeSlider_->setTickPosition(QSlider::TicksBelow);
    monoSizeSlider_->setTickInterval(1);
    monoSizeLabel_->setObjectName(QStringLiteral("settingsMonoSizeLabel"));
    monoSizeLabel_->setMinimumWidth(44);
    sizeRow->addWidget(monoSizeSlider_, 1);
    sizeRow->addWidget(monoSizeLabel_);
    fontForm->addRow(text("字体大小："), sizeRow);
    fontCardLayout->addLayout(fontForm);
    fontLayout->addWidget(fontCard);

    QVBoxLayout* previewCardLayout = nullptr;
    QFrame* previewCard = makeCard(text("实时代码与十六进制预览"), fontPage, &previewCardLayout);
    fontPreview_->setObjectName(QStringLiteral("settingsFontPreview"));
    fontPreview_->setReadOnly(true);
    fontPreview_->setMaximumHeight(130);
    fontPreview_->setPlainText(text(
        "00000000  4D 5A 90 00 03 00 00 00  04 00 00 00 FF FF 00 00  |MZ..............|\n"
        "// 文本与三方合并视口示例\n"
        "bool compareBlock(quint64 offset, int length) { return length > 0; }"));
    previewCardLayout->addWidget(fontPreview_);
    fontLayout->addWidget(previewCard);
    fontLayout->addStretch(1);

    connect(monoFamilyCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsDialog::updateFontPreview);
    connect(monoSizeSlider_, &QSlider::valueChanged,
            this, &SettingsDialog::updateFontPreview);
    updateFontPreview();
    addNav(text("对比字体与视口"), apptheme::IconId::TextCompare, fontPage);

    // 3. 启动页与路由
    QWidget* startupPage = new QWidget(this);
    startupPage->setObjectName(QStringLiteral("settingsStartupTab"));
    QVBoxLayout* startupLayout = new QVBoxLayout(startupPage);
    startupLayout->setContentsMargins(16, 12, 16, 12);
    startupLayout->setSpacing(12);

    QVBoxLayout* startupCardLayout = nullptr;
    QFrame* startupCard = makeCard(text("启动页与智能路由"), startupPage, &startupCardLayout);
    QFormLayout* startupForm = new QFormLayout();
    startupForm->setSpacing(10);
    startupCombo_->setObjectName(QStringLiteral("settingsStartupPage"));
    startupCombo_->addItem(text("现代主页（默认）"), QStringLiteral("home"));
    startupCombo_->addItem(text("二进制比较"), QStringLiteral("binary"));
    startupCombo_->addItem(text("文本比较"), QStringLiteral("text"));
    startupCombo_->addItem(text("文件夹比较"), QStringLiteral("folder"));
    const int startupIndex = startupCombo_->findData(apptheme::startupPage());
    startupCombo_->setCurrentIndex(startupIndex >= 0 ? startupIndex : 0);
    startupCombo_->setAccessibleName(text("默认启动页"));
    startupCombo_->setToolTip(text("无命令行参数直接打开 Compare 时进入的默认页面。"));
    startupForm->addRow(text("默认启动页："), startupCombo_);
    QLabel* routeHint = new QLabel(
        text("从命令行、资源管理器右键或拖放两个文件时，Compare 会依据「格式与归档规则」自动路由到对应比较视图。"),
        startupCard);
    routeHint->setWordWrap(true);
    startupForm->addRow(QString(), routeHint);
    startupCardLayout->addLayout(startupForm);
    startupLayout->addWidget(startupCard);

    QVBoxLayout* defaultsCardLayout = nullptr;
    QFrame* defaultsCard = makeCard(text("工作流会话默认模板"), startupPage, &defaultsCardLayout);
    defaultsCard->setObjectName(QStringLiteral("settingsSessionDefaultsCard"));
    QHBoxLayout* defaultsTop = new QHBoxLayout();
    QLabel* defaultsHint = new QLabel(
        text("在任意比较页菜单中执行「将当前规则设为新建默认值」后，后续新建同类会话将自动套用这些规则。"),
        defaultsCard);
    defaultsHint->setWordWrap(true);
    clearAllDefaultsBtn_ = new QPushButton(text("清空全部默认模板"), defaultsCard);
    clearAllDefaultsBtn_->setObjectName(QStringLiteral("settingsClearAllDefaults"));
    clearAllDefaultsBtn_->setIcon(apptheme::icon(apptheme::IconId::Reset));
    connect(clearAllDefaultsBtn_, &QPushButton::clicked, this, [this]() {
        sessiondefaults::clearAllDefaults();
        refreshSessionDefaultsTable();
    });
    defaultsTop->addWidget(defaultsHint, 1);
    defaultsTop->addWidget(clearAllDefaultsBtn_);
    defaultsCardLayout->addLayout(defaultsTop);

    defaultsTable_ = new QTableWidget(defaultsCard);
    defaultsTable_->setObjectName(QStringLiteral("settingsDefaultsTable"));
    defaultsTable_->setFrameShape(QFrame::NoFrame);
    defaultsTable_->setMinimumHeight(200);
    defaultsTable_->setColumnCount(3);
    defaultsTable_->setHorizontalHeaderLabels({text("工作流类型"), text("默认模板状态"), text("操作")});
    defaultsTable_->setSelectionMode(QAbstractItemView::NoSelection);
    defaultsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    defaultsTable_->setAlternatingRowColors(true);
    defaultsTable_->verticalHeader()->setVisible(false);
    defaultsTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    defaultsTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    defaultsTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    defaultsCardLayout->addWidget(defaultsTable_, 1);
    refreshSessionDefaultsTable();
    startupLayout->addWidget(defaultsCard, 1);
    addNav(text("启动页与路由"), apptheme::IconId::Home, startupPage);

    // 4. 格式与归档规则
    QWidget* formatPage = new QWidget(this);
    formatPage->setObjectName(QStringLiteral("settingsFormatPage"));
    QVBoxLayout* formatLayout = new QVBoxLayout(formatPage);
    formatLayout->setContentsMargins(16, 12, 16, 12);
    formatLayout->setSpacing(10);

    QHBoxLayout* formatCommands = new QHBoxLayout();
    QLabel* formatSummary = new QLabel(
        text("管理文件格式启用状态与自定义扩展名掩码（空格或分号分隔，同时驱动界面与命令行智能路由）。"),
        formatPage);
    formatSummary->setObjectName(QStringLiteral("settingsFormatSummary"));
    formatSummary->setWordWrap(true);
    QPushButton* resetFormatsButton = new QPushButton(text("恢复默认"), formatPage);
    resetFormatsButton->setObjectName(QStringLiteral("settingsFormatReset"));
    resetFormatsButton->setIcon(apptheme::icon(apptheme::IconId::Reset));
    resetFormatsButton->setToolTip(text("将格式启用状态和自定义扩展名掩码恢复为内置默认值，保存后生效。"));
    formatCommands->addWidget(formatSummary, 1);
    formatCommands->addWidget(resetFormatsButton);
    formatLayout->addLayout(formatCommands);

    QTableWidget* formatTable = new QTableWidget(formatPage);
    formatTable->setObjectName(QStringLiteral("settingsFormatTable"));
    formatTable->setFrameShape(QFrame::NoFrame);
    formatTable->setMinimumHeight(220);
    formatTable->setColumnCount(7);
    formatTable->setHorizontalHeaderLabels({
        text("启用"), text("分类"), text("格式"), text("后缀匹配"),
        text("目标视图"), text("优先级"), text("实际能力")
    });
    formatTable->setRowCount(0);
    formatTable->setSelectionMode(QAbstractItemView::NoSelection);
    formatTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    formatTable->setWordWrap(true);
    formatTable->setAlternatingRowColors(true);
    formatTable->horizontalHeader()->setStretchLastSection(true);
    formatTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    formatTable->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
    formatTable->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    formatTable->verticalHeader()->setVisible(false);

    const QVector<formatregistry::Rule> formatRules = formatregistry::rules();
    for (const formatregistry::Rule& rule : formatRules) {
        const int row = formatTable->rowCount();
        formatTable->insertRow(row);
        formatTable->setItem(row, 1, new QTableWidgetItem(rule.category));
        formatTable->setItem(row, 2, new QTableWidgetItem(rule.name));
        auto* maskEdit = new QLineEdit(rule.masks.join(QLatin1Char(' ')), formatTable);
        maskEdit->setObjectName(QStringLiteral("formatMasks_") + rule.id);
        maskEdit->setMinimumWidth(160);
        if (rule.id == QLatin1String("binary")) {
            maskEdit->setReadOnly(true);
            maskEdit->setToolTip(text("二进制比较作为兜底视图固定匹配全部文件 (*)。"));
        } else {
            maskEdit->setPlaceholderText(text("例如：*.csv *.tsv *.custom"));
            maskEdit->setToolTip(text("以空格或分号分隔通配符掩码；留空将恢复内置默认值。"));
        }
        formatTable->setCellWidget(row, 3, maskEdit);
        formatMaskEdits_.append(maskEdit);
        formatTable->setItem(row, 4, new QTableWidgetItem(
            rule.targetView + text("；手动指定：")
            + (rule.manuallySelectable ? text("是") : text("否"))));
        formatTable->setItem(row, 5, new QTableWidgetItem(QString::number(rule.priority)));
        formatTable->setItem(row, 6, new QTableWidgetItem(rule.capability));

        QWidget* checkCell = new QWidget(formatTable);
        QHBoxLayout* checkLayout = new QHBoxLayout(checkCell);
        checkLayout->setContentsMargins(0, 0, 0, 0);
        checkLayout->setAlignment(Qt::AlignCenter);
        QCheckBox* enabled = new QCheckBox(text("启用"), checkCell);
        enabled->setObjectName(QStringLiteral("formatEnabled_") + rule.id);
        enabled->setChecked(rule.enabled);
        enabled->setAccessibleDescription(
            text("启用或禁用") + rule.name + text("的新建会话入口。"));
        checkLayout->addWidget(enabled);
        formatTable->setCellWidget(row, 0, checkCell);
        formatChecks_.append(enabled);
        formatIds_.append(rule.id);
    }
    formatLayout->addWidget(formatTable, 1);
    connect(resetFormatsButton, &QPushButton::clicked,
            this, &SettingsDialog::resetFormatChecks);
    addNav(text("格式与归档规则"), apptheme::IconId::ArchiveCompare, formatPage);

    // 5. 快捷键编辑器（冲突检测 + 重置）
    QWidget* shortcutsPage = new QWidget(this);
    shortcutsPage->setObjectName(QStringLiteral("settingsShortcutsPage"));
    QVBoxLayout* scLayout = new QVBoxLayout(shortcutsPage);
    scLayout->setContentsMargins(16, 12, 16, 12);
    scLayout->setSpacing(10);

    QHBoxLayout* scHeader = new QHBoxLayout;
    QLabel* scTitle = new QLabel(text("快捷键编辑器（点击单元格录入新按键，自动检测冲突）"), shortcutsPage);
    scTitle->setProperty("paneHeader", true);
    QPushButton* resetScBtn = new QPushButton(text("恢复默认快捷键"), shortcutsPage);
    resetScBtn->setObjectName(QStringLiteral("settingsResetShortcutsButton"));
    scHeader->addWidget(scTitle, 1);
    scHeader->addWidget(resetScBtn);
    scLayout->addLayout(scHeader);

    shortcutConflictLabel_ = new QLabel(shortcutsPage);
    shortcutConflictLabel_->setObjectName(QStringLiteral("settingsShortcutConflictLabel"));
    shortcutConflictLabel_->setProperty("role", QStringLiteral("dangerText"));
    shortcutConflictLabel_->setVisible(false);
    scLayout->addWidget(shortcutConflictLabel_);

    shortcutTable_ = new QTableWidget(shortcutsPage);
    shortcutTable_->setObjectName(QStringLiteral("settingsShortcutTable"));
    shortcutTable_->setMinimumHeight(220);
    shortcutTable_->setColumnCount(3);
    shortcutTable_->setHorizontalHeaderLabels({text("功能"), text("当前快捷键"), text("默认值")});
    shortcutTable_->verticalHeader()->setVisible(false);
    shortcutTable_->setSelectionMode(QAbstractItemView::NoSelection);
    shortcutTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    shortcutTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    shortcutTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    shortcutTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);

    const QVector<apptheme::ShortcutEntry> scDefs = apptheme::shortcutDefinitions();
    shortcutTable_->setRowCount(scDefs.size());
    for (int i = 0; i < scDefs.size(); ++i) {
        const auto& def = scDefs.at(i);
        shortcutTable_->setItem(i, 0, new QTableWidgetItem(def.label));
        auto* edit = new QKeySequenceEdit(QKeySequence(apptheme::customShortcut(def.id)), shortcutTable_);
        edit->setObjectName(QStringLiteral("shortcutEdit_") + def.id);
        connect(edit, &QKeySequenceEdit::keySequenceChanged, this, &SettingsDialog::checkShortcutConflicts);
        shortcutTable_->setCellWidget(i, 1, edit);
        shortcutTable_->setItem(i, 2, new QTableWidgetItem(def.defaultSequence));
        shortcutEdits_.append(edit);
        shortcutIds_.append(def.id);
    }
    scLayout->addWidget(shortcutTable_, 1);
    connect(resetScBtn, &QPushButton::clicked, this, [this, scDefs]() {
        for (int i = 0; i < scDefs.size() && i < shortcutEdits_.size(); ++i) {
            shortcutEdits_.at(i)->setKeySequence(QKeySequence(scDefs.at(i).defaultSequence));
        }
        checkShortcutConflicts();
    });
    checkShortcutConflicts();
    addNav(text("快捷键"), apptheme::IconId::Search, shortcutsPage);

    // 6. 工具集成与配置包
    integrationPage_ = new SettingsIntegrationPage(this);
    connect(integrationPage_, &SettingsIntegrationPage::bundleImported, this, [this]() {
        reloadFromPreferences();
        PreferencesBus::instance().notifyAllChanged();
    });
    addNav(text("工具集成与配置"), apptheme::IconId::Settings, integrationPage_);

    connect(navList_, &QListWidget::currentRowChanged,
            pageStack_, &QStackedWidget::setCurrentIndex);
    navList_->setCurrentRow(0);

    QDialogButtonBox* buttons = new QDialogButtonBox(
        QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    buttons->setObjectName(QStringLiteral("settingsButtons"));
    QPushButton* saveButton = buttons->button(QDialogButtonBox::Save);
    saveButton->setText(text("保存"));
    saveButton->setProperty("primaryAction", true);
    if (QStyle* st = saveButton->style()) {
        st->unpolish(saveButton);
        st->polish(saveButton);
    }
    saveButton->update();
    saveButton->setDefault(true);
    buttons->button(QDialogButtonBox::Cancel)->setText(text("取消"));

    QHBoxLayout* body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    body->addWidget(navList_);
    QFrame* sep = new QFrame(this);
    sep->setFrameShape(QFrame::VLine);
    sep->setFrameShadow(QFrame::Plain);
    body->addWidget(sep);
    body->addWidget(pageStack_, 1);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);
    layout->addLayout(body, 1);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
}

void SettingsDialog::updateFontPreview()
{
    const int pt = monoSizeSlider_->value();
    monoSizeLabel_->setText(QStringLiteral("%1 pt").arg(pt));
    QFont previewFont = apptheme::monoFont(pt);
    const QString fam = monoFamilyCombo_->currentData().toString().trimmed();
    if (!fam.isEmpty()) {
        previewFont.setFamily(fam);
    }
    fontPreview_->setFont(previewFont);
    if (fontPreview_->document()) {
        fontPreview_->document()->setDefaultFont(previewFont);
    }
}

void SettingsDialog::saveAppearanceSettings()
{
    if (themeCombo_) {
        apptheme::setMode(apptheme::parseMode(themeCombo_->currentData().toString()));
    }
    if (accentCombo_) {
        apptheme::setAccentMode(apptheme::parseAccentMode(accentCombo_->currentData().toString()));
    }
    if (smoothScrollCheck_) {
        apptheme::setSmoothScrolling(smoothScrollCheck_->isChecked());
    }
    if (startupCombo_) {
        apptheme::setStartupPage(startupCombo_->currentData().toString());
    }
    if (monoFamilyCombo_) {
        apptheme::setMonoFontFamily(monoFamilyCombo_->currentData().toString());
    }
    if (monoSizeSlider_) {
        apptheme::setMonoFontSize(monoSizeSlider_->value());
    }
}

void SettingsDialog::saveFormatSettings()
{
    for (int index = 0; index < formatChecks_.size() && index < formatIds_.size(); ++index) {
        const QString& id = formatIds_.at(index);
        formatregistry::setEnabled(id, formatChecks_.at(index)->isChecked());
        if (index < formatMaskEdits_.size() && id != QLatin1String("binary")) {
            const QStringList parsed = formatregistry::parseMaskString(
                formatMaskEdits_.at(index)->text());
            formatregistry::setMasks(
                id, parsed.isEmpty() ? formatregistry::defaultMasks(id) : parsed);
        }
    }
}

void SettingsDialog::resetFormatChecks()
{
    const QVector<formatregistry::Rule> defaults = formatregistry::defaultRules();
    for (int index = 0; index < formatChecks_.size() && index < formatIds_.size(); ++index) {
        for (const formatregistry::Rule& rule : defaults) {
            if (rule.id == formatIds_.at(index)) {
                formatChecks_.at(index)->setChecked(rule.defaultEnabled);
                if (index < formatMaskEdits_.size()) {
                    formatMaskEdits_.at(index)->setText(rule.masks.join(QLatin1Char(' ')));
                }
                break;
            }
        }
    }
}

void SettingsDialog::refreshSessionDefaultsTable()
{
    if (!defaultsTable_) return;
    const QStringList workflows = sessiondefaults::supportedWorkflowIds();
    defaultsTable_->setRowCount(workflows.size());
    bool anyCustom = false;
    for (int row = 0; row < workflows.size(); ++row) {
        const QString& wfId = workflows.at(row);
        const bool custom = sessiondefaults::hasDefaultState(wfId);
        anyCustom = anyCustom || custom;
        defaultsTable_->setItem(row, 0, new QTableWidgetItem(sessiondefaults::workflowDisplayName(wfId)));
        defaultsTable_->setItem(row, 1, new QTableWidgetItem(
            custom ? text("已自定义（%1 项规则）").arg(sessiondefaults::customizedFieldCount(wfId))
                   : text("出厂默认")));
        auto* btn = new QPushButton(text("恢复默认"), defaultsTable_);
        btn->setObjectName(QStringLiteral("clearDefault_") + wfId);
        btn->setEnabled(custom);
        connect(btn, &QPushButton::clicked, this, [this, wfId]() {
            sessiondefaults::clearDefaultState(wfId);
            refreshSessionDefaultsTable();
        });
        defaultsTable_->setCellWidget(row, 2, btn);
    }
    if (clearAllDefaultsBtn_) {
        clearAllDefaultsBtn_->setEnabled(anyCustom);
    }
}

void SettingsDialog::checkShortcutConflicts()
{
    if (!shortcutTable_ || !shortcutConflictLabel_) return;
    QMap<QString, QVector<int>> bySeq;
    for (int i = 0; i < shortcutEdits_.size(); ++i) {
        const QString seq = shortcutEdits_.at(i)->keySequence().toString(QKeySequence::PortableText).trimmed();
        if (!seq.isEmpty()) bySeq[seq].append(i);
    }
    QStringList conflicts;
    for (int i = 0; i < shortcutEdits_.size(); ++i) {
        if (QTableWidgetItem* item = shortcutTable_->item(i, 0)) {
            item->setBackground(QBrush());
        }
    }
    for (auto it = bySeq.constBegin(); it != bySeq.constEnd(); ++it) {
        if (it.value().size() > 1) {
            conflicts << it.key();
            for (int row : it.value()) {
                if (QTableWidgetItem* item = shortcutTable_->item(row, 0)) {
                    const bool dark = apptheme::isDark();
                    QColor conflictBg = apptheme::tokens(dark).danger;
                    conflictBg.setAlpha(dark ? 56 : 36);
                    item->setBackground(conflictBg);
                }
            }
        }
    }
    if (conflicts.isEmpty()) {
        shortcutConflictLabel_->setVisible(false);
    } else {
        shortcutConflictLabel_->setText(text("检测到快捷键冲突：%1（请调整后再保存）").arg(conflicts.join(QStringLiteral("、"))));
        shortcutConflictLabel_->setVisible(true);
    }
}

bool SettingsDialog::previewPaletteDark() const
{
    if (!themeCombo_) return apptheme::isDark();
    return apptheme::isDark(apptheme::parseMode(themeCombo_->currentData().toString()));
}

void SettingsDialog::openPalettePicker(int index)
{
    const bool dark = previewPaletteDark();
    QVector<QColor>& bucket = dark ? pendingDiffColorsDark_ : pendingDiffColorsLight_;
    if (index < 0 || index >= bucket.size()) return;
    const QColor picked = QColorDialog::getColor(bucket.at(index), this, text("选择差异高亮色"));
    if (picked.isValid()) {
        bucket[index] = picked;
        if (dark) paletteDirtyDark_ = true;
        else paletteDirtyLight_ = true;
        refreshPaletteSwatches();
    }
}

void SettingsDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        checkShortcutConflicts();
        refreshPaletteSwatches();
    }
}

bool SettingsDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonRelease) {
        const auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() == Qt::LeftButton) {
            const int idx = paletteColorPreviews_.indexOf(qobject_cast<ColorSwatchWidget*>(watched));
            if (idx >= 0) {
                openPalettePicker(idx);
                return true;
            }
        }
    }
    return QDialog::eventFilter(watched, event);
}

void SettingsDialog::refreshPaletteSwatches()
{
    const bool dark = previewPaletteDark();
    const QVector<QColor>& bucket = dark ? pendingDiffColorsDark_ : pendingDiffColorsLight_;
    for (int i = 0; i < paletteSwatches_.size() && i < bucket.size(); ++i) {
        const QColor& c = bucket.at(i);
        if (i < paletteColorPreviews_.size() && paletteColorPreviews_.at(i)) {
            paletteColorPreviews_.at(i)->setColor(c);
        }
        paletteSwatches_.at(i)->setText(c.name(QColor::HexRgb).toUpper());
    }
}

void SettingsDialog::savePaletteAndShortcuts()
{
    const QVector<apptheme::DiffColorRole> roles = {
        apptheme::DiffColorRole::Equal,
        apptheme::DiffColorRole::Different,
        apptheme::DiffColorRole::LeftOnly,
        apptheme::DiffColorRole::RightOnly,
        apptheme::DiffColorRole::Conflict,
        apptheme::DiffColorRole::MinorDiff
    };
    if (paletteDirtyLight_) {
        for (int i = 0; i < roles.size() && i < pendingDiffColorsLight_.size(); ++i) {
            apptheme::setDiffColor(roles.at(i), pendingDiffColorsLight_.at(i), false);
        }
    }
    if (paletteDirtyDark_) {
        for (int i = 0; i < roles.size() && i < pendingDiffColorsDark_.size(); ++i) {
            apptheme::setDiffColor(roles.at(i), pendingDiffColorsDark_.at(i), true);
        }
    }
    for (int i = 0; i < shortcutIds_.size() && i < shortcutEdits_.size(); ++i) {
        const QString seq = shortcutEdits_.at(i)->keySequence().toString(QKeySequence::PortableText).trimmed();
        if (!seq.isEmpty()) {
            apptheme::setCustomShortcut(shortcutIds_.at(i), seq);
        }
    }
}

void SettingsDialog::reloadFromPreferences()
{
    if (themeCombo_) {
        const int idx = themeCombo_->findData(apptheme::modeKey(apptheme::currentMode()));
        themeCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    if (accentCombo_) {
        const int idx = accentCombo_->findData(apptheme::accentModeKey(apptheme::currentAccentMode()));
        accentCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    if (smoothScrollCheck_) {
        smoothScrollCheck_->setChecked(apptheme::smoothScrolling());
    }
    if (startupCombo_) {
        const int idx = startupCombo_->findData(apptheme::startupPage());
        startupCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    if (monoFamilyCombo_) {
        const QString fam = apptheme::monoFontFamily();
        if (!fam.isEmpty() && monoFamilyCombo_->findData(fam) < 0) {
            monoFamilyCombo_->addItem(fam, fam);
        }
        const int idx = monoFamilyCombo_->findData(fam);
        monoFamilyCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    if (monoSizeSlider_) {
        monoSizeSlider_->setValue(apptheme::monoFontSize());
    }
    updateFontPreview();

    const QVector<apptheme::DiffColorRole> roles = {
        apptheme::DiffColorRole::Equal,
        apptheme::DiffColorRole::Different,
        apptheme::DiffColorRole::LeftOnly,
        apptheme::DiffColorRole::RightOnly,
        apptheme::DiffColorRole::Conflict,
        apptheme::DiffColorRole::MinorDiff
    };
    for (int i = 0; i < roles.size() && i < pendingDiffColorsLight_.size(); ++i) {
        pendingDiffColorsLight_[i] = apptheme::diffColor(roles.at(i), false);
    }
    for (int i = 0; i < roles.size() && i < pendingDiffColorsDark_.size(); ++i) {
        pendingDiffColorsDark_[i] = apptheme::diffColor(roles.at(i), true);
    }
    paletteDirtyLight_ = false;
    paletteDirtyDark_ = false;
    refreshPaletteSwatches();

    const QVector<formatregistry::Rule> formatRules = formatregistry::rules();
    for (int i = 0; i < formatIds_.size() && i < formatChecks_.size(); ++i) {
        for (const formatregistry::Rule& r : formatRules) {
            if (r.id == formatIds_.at(i)) {
                formatChecks_.at(i)->setChecked(r.enabled);
                if (i < formatMaskEdits_.size()) {
                    formatMaskEdits_.at(i)->setText(r.masks.join(QLatin1Char(' ')));
                }
                break;
            }
        }
    }
    for (int i = 0; i < shortcutIds_.size() && i < shortcutEdits_.size(); ++i) {
        shortcutEdits_.at(i)->setKeySequence(QKeySequence(apptheme::customShortcut(shortcutIds_.at(i))));
    }
    checkShortcutConflicts();
    refreshSessionDefaultsTable();
}

void SettingsDialog::accept()
{
    checkShortcutConflicts();
    if (shortcutConflictLabel_ && shortcutConflictLabel_->isVisible()) {
        QMessageBox::warning(this, text("快捷键冲突"), shortcutConflictLabel_->text());
        return;
    }
    saveAppearanceSettings();
    saveFormatSettings();
    savePaletteAndShortcuts();
    PreferencesBus::instance().notifyAllChanged();
    QDialog::accept();
}
