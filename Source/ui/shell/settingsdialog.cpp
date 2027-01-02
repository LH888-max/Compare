#include "settingsdialog.h"
#include "settingsintegrationpage.h"

#include "apptheme.h"
#include "colorswatchwidget.h"
#include "formatregistry.h"
#include "helpcontent.h"
#include "i18n.h"
#include "workflowid.h"
#include "preferencesbus.h"
#include "segmentedgroup.h"
#include "sessiondefaults.h"
#include "settingsstore.h"
#include "toggleswitch.h"

#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCheckBox>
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
#include <QToolButton>
#include <QVBoxLayout>

namespace {


QFrame* makeDivider(QWidget* parent)
{
    auto* divider = new QFrame(parent);
    divider->setProperty("unifiedDivider", true);
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Plain);
    return divider;
}

QLabel* makeGroupHeader(const QString& title, QWidget* parent)
{
    auto* header = new QLabel(title, parent);
    header->setProperty("role", QStringLiteral("groupHeader"));
    return header;
}

// macOS System Settings style: external small muted title + white/surface rounded Unified Panel
QWidget* makeCard(const QString& title, QWidget* parent, QVBoxLayout** outLayout)
{
    auto* wrap = new QWidget(parent);
    auto* wrapLay = new QVBoxLayout(wrap);
    wrapLay->setContentsMargins(0, 0, 0, 0);
    wrapLay->setSpacing(6);
    if (!title.isEmpty()) {
        wrapLay->addWidget(makeGroupHeader(title, wrap));
    }
    auto* card = new QFrame(wrap);
    card->setProperty("unifiedGroup", true);
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 12, 16, 12);
    layout->setSpacing(10);
    wrapLay->addWidget(card);
    if (outLayout) *outLayout = layout;
    return wrap;
}

QWidget* makeSettingRow(const QString& title, const QString& subtitle, QWidget* control, QWidget* parent)
{
    auto* row = new QWidget(parent);
    auto* rowLay = new QHBoxLayout(row);
    rowLay->setContentsMargins(0, 2, 0, 2);
    rowLay->setSpacing(12);
    auto* textCol = new QVBoxLayout;
    textCol->setSpacing(1);
    auto* titleLbl = new QLabel(title, row);
    rowLay->addLayout(textCol, 1);
    textCol->addWidget(titleLbl);
    if (!subtitle.isEmpty()) {
        auto* subLbl = new QLabel(subtitle, row);
        subLbl->setProperty("role", QStringLiteral("mutedHint"));
        subLbl->setWordWrap(true);
        textCol->addWidget(subLbl);
    }
    if (control) {
        rowLay->addWidget(control, 0, Qt::AlignVCenter | Qt::AlignRight);
    }
    return row;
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
    setWindowTitle(i18n::tr("设置"));
    resize(1040, 620);
    setMinimumSize(760, 480);
    setAttribute(Qt::WA_DeleteOnClose);

    navList_->setObjectName(QStringLiteral("settingsNav"));
    navList_->setFixedWidth(224);
    navList_->setFrameShape(QFrame::NoFrame);
    navList_->setIconSize(QSize(16, 16));
    navList_->setSpacing(3);
    pageStack_->setObjectName(QStringLiteral("settingsPages"));
    initialThemeMode_ = apptheme::currentMode();
    initialAccentMode_ = apptheme::currentAccentMode();

    const auto addNav = [this](const QString& label, const QString& keywords,
                               apptheme::IconId icon, QWidget* page) {
        QListWidgetItem* item = new QListWidgetItem(apptheme::icon(icon), label, navList_);
        item->setSizeHint(QSize(0, 34));
        navList_->addItem(item);
        navKeywords_.append((label + QLatin1Char(' ') + keywords).toLower());
        pageStack_->addWidget(wrapPageInScrollArea(page, pageStack_));
    };

    // 1. 外观与主题
    QWidget* appearancePage = new QWidget(this);
    appearancePage->setObjectName(QStringLiteral("settingsAppearancePage"));
    QVBoxLayout* appearanceLayout = new QVBoxLayout(appearancePage);
    appearanceLayout->setContentsMargins(20, 16, 20, 16);
    appearanceLayout->setSpacing(16);

    QVBoxLayout* themeCardLayout = nullptr;
    QWidget* themeCard = makeCard(i18n::tr("外观与主题"), appearancePage, &themeCardLayout);
    themeCard->setObjectName(QStringLiteral("settingsThemeCard"));

    // Keep QComboBox#settingsThemeMode synced bidirectionally behind the Apple segmented control
    themeCombo_->setObjectName(QStringLiteral("settingsThemeMode"));
    themeCombo_->addItem(i18n::tr("跟随 Windows 系统（自动）"), QStringLiteral("system"));
    themeCombo_->addItem(i18n::tr("现代浅色"), QStringLiteral("light"));
    themeCombo_->addItem(i18n::tr("现代深色"), QStringLiteral("dark"));
    const int modeIndex = themeCombo_->findData(apptheme::modeKey(apptheme::currentMode()));
    themeCombo_->setCurrentIndex(modeIndex >= 0 ? modeIndex : 0);
    themeCombo_->setAccessibleName(i18n::tr("界面主题模式"));
    themeCombo_->setVisible(false);

    auto* themeSeg = new SegmentedGroup(themeCard);
    themeSeg->setObjectName(QStringLiteral("settingsThemeSegment"));
    auto* themeBtnGroup = new QButtonGroup(themeSeg);
    themeBtnGroup->setExclusive(true);
    const QVector<QPair<QString, QString>> modeSpecs = {
        {QStringLiteral("system"), i18n::tr("跟随系统")},
        {QStringLiteral("light"), i18n::tr("浅色")},
        {QStringLiteral("dark"), i18n::tr("深色")}
    };
    QList<QAbstractButton*> modeBtns;
    for (int i = 0; i < modeSpecs.size(); ++i) {
        auto* btn = new QPushButton(modeSpecs.at(i).second, themeSeg);
        btn->setCheckable(true);
        btn->setAutoDefault(false);
        btn->setProperty("modeKey", modeSpecs.at(i).first);
        themeBtnGroup->addButton(btn, i);
        themeSeg->addButton(btn);
        modeBtns.append(btn);
    }
    auto syncThemeSeg = [this, modeBtns]() {
        const QString cur = themeCombo_->currentData().toString();
        for (QAbstractButton* b : modeBtns) {
            b->setChecked(b->property("modeKey").toString() == cur);
        }
    };
    syncThemeSeg();
    connect(themeBtnGroup, &QButtonGroup::idClicked, this, [this](int id) {
        if (id >= 0 && id < themeCombo_->count()) {
            themeCombo_->setCurrentIndex(id);
        }
    });
    connect(themeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this, syncThemeSeg](int) {
        syncThemeSeg();
        if (reloadingPreferences_) return;
        livePreviewActive_ = true;
        apptheme::setMode(apptheme::parseMode(themeCombo_->currentData().toString()));
        PreferencesBus::instance().notifyThemeChanged();
    });
    themeCardLayout->addWidget(makeSettingRow(
        i18n::tr("主题模式"), i18n::tr("选择浅色、深色或自动跟随 Windows 系统"), themeSeg, themeCard));
    themeCardLayout->addWidget(makeDivider(themeCard));

    // Keep QComboBox#settingsAccentMode synced bidirectionally behind the Apple segmented control
    accentCombo_->setObjectName(QStringLiteral("settingsAccentMode"));
    accentCombo_->addItem(i18n::tr("品牌湛蓝（默认）"), QStringLiteral("brand"));
    accentCombo_->addItem(i18n::tr("跟随 Windows 系统强调色"), QStringLiteral("system"));
    const int accentIndex = accentCombo_->findData(
        apptheme::accentModeKey(apptheme::currentAccentMode()));
    accentCombo_->setCurrentIndex(accentIndex >= 0 ? accentIndex : 0);
    accentCombo_->setAccessibleName(i18n::tr("强调色模式"));
    accentCombo_->setVisible(false);

    auto* accentSeg = new SegmentedGroup(themeCard);
    accentSeg->setObjectName(QStringLiteral("settingsAccentSegment"));
    auto* accentBtnGroup = new QButtonGroup(accentSeg);
    accentBtnGroup->setExclusive(true);
    auto* brandAccentBtn = new QPushButton(i18n::tr("默认蓝"), accentSeg);
    brandAccentBtn->setCheckable(true);
    brandAccentBtn->setAutoDefault(false);
    auto* sysAccentBtn = new QPushButton(i18n::tr("跟随系统"), accentSeg);
    sysAccentBtn->setCheckable(true);
    sysAccentBtn->setAutoDefault(false);
    accentBtnGroup->addButton(brandAccentBtn, 0);
    accentBtnGroup->addButton(sysAccentBtn, 1);
    accentSeg->addButton(brandAccentBtn);
    accentSeg->addButton(sysAccentBtn);
    auto syncAccentSeg = [this, brandAccentBtn, sysAccentBtn]() {
        const bool isSys = (accentCombo_->currentData().toString() == QLatin1String("system"));
        brandAccentBtn->setChecked(!isSys);
        sysAccentBtn->setChecked(isSys);
    };
    syncAccentSeg();
    connect(accentBtnGroup, &QButtonGroup::idClicked, this, [this](int id) {
        if (id >= 0 && id < accentCombo_->count()) {
            accentCombo_->setCurrentIndex(id);
        }
    });
    connect(accentCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this, syncAccentSeg](int) {
        syncAccentSeg();
        if (reloadingPreferences_) return;
        livePreviewActive_ = true;
        apptheme::setAccentMode(apptheme::parseAccentMode(accentCombo_->currentData().toString()));
        PreferencesBus::instance().notifyThemeChanged();
    });
    themeCardLayout->addWidget(makeSettingRow(
        i18n::tr("强调色"), i18n::tr("使用品牌蓝或跟随 Windows 11 系统强调色"), accentSeg, themeCard));
    themeCardLayout->addWidget(makeDivider(themeCard));

    languageCombo_ = new QComboBox(themeCard);
    languageCombo_->setObjectName(QStringLiteral("settingsLanguageMode"));
    languageCombo_->addItem(i18n::tr("跟随系统（自动）"), QString::fromLatin1(i18n::kAutoLanguage));
    languageCombo_->addItem(QStringLiteral("简体中文"), QString::fromLatin1(i18n::kChineseLanguage));
    languageCombo_->addItem(QStringLiteral("English"), QString::fromLatin1(i18n::kEnglishLanguage));
    const int langIdx = languageCombo_->findData(settingsstore::readLanguage());
    languageCombo_->setCurrentIndex(langIdx >= 0 ? langIdx : 1);
    languageCombo_->setAccessibleName(i18n::tr("界面语言"));
    languageCombo_->setMinimumWidth(180);
    themeCardLayout->addWidget(makeSettingRow(
        i18n::tr("界面语言"),
        i18n::tr("切换后支持一键无损重启并自动恢复当前工作区"),
        languageCombo_, themeCard));
    themeCardLayout->addWidget(makeDivider(themeCard));

    smoothScrollCheck_ = new ToggleSwitch(themeCard);
    smoothScrollCheck_->setObjectName(QStringLiteral("settingsSmoothScroll"));
    smoothScrollCheck_->setChecked(apptheme::smoothScrolling());
    smoothScrollCheck_->setToolTip(i18n::tr("开启后滚轮滚动与差异跳转使用平滑缓动动画；关闭后立即定位。"));
    themeCardLayout->addWidget(makeSettingRow(
        i18n::tr("平滑滚动与差异跳转动画"),
        i18n::tr("启用 60/120Hz 惯性滚动与 F7/F8 缓动定位"),
        smoothScrollCheck_, themeCard));
    themeCardLayout->addWidget(makeDivider(themeCard));

    classicMenuCheck_ = new ToggleSwitch(themeCard);
    classicMenuCheck_->setObjectName(QStringLiteral("settingsClassicMenu"));
    classicMenuCheck_->setChecked(apptheme::classicMenu());
    classicMenuCheck_->setToolTip(i18n::tr("开启后在标签栏下方展开传统顶部菜单栏，支持 Alt+S / Alt+F / Alt+E / Alt+V 快捷键访问。"));
    themeCardLayout->addWidget(makeSettingRow(
        i18n::tr("显示经典菜单栏"),
        i18n::tr("在标签栏下方展开传统菜单栏（支持 Alt+S / Alt+F / Alt+E / Alt+V）"),
        classicMenuCheck_, themeCard));
    appearanceLayout->addWidget(themeCard);

    // Diff Color Palette Card (theme-isolated Light & Dark slots)
    QVBoxLayout* paletteCardLayout = nullptr;
    QWidget* paletteCard = makeCard(i18n::tr("差异调色盘（按浅/深主题独立保存）"), appearancePage, &paletteCardLayout);
    paletteCard->setObjectName(QStringLiteral("settingsDiffPaletteCard"));
    QGridLayout* paletteGrid = new QGridLayout();
    paletteGrid->setHorizontalSpacing(12);
    paletteGrid->setVerticalSpacing(8);
    const QVector<QPair<apptheme::DiffColorRole, QString>> paletteRoles = {
        {apptheme::DiffColorRole::Equal, i18n::tr("相同项")},
        {apptheme::DiffColorRole::Different, i18n::tr("差异项")},
        {apptheme::DiffColorRole::LeftOnly, i18n::tr("仅左侧 / 左侧较新")},
        {apptheme::DiffColorRole::RightOnly, i18n::tr("仅右侧 / 右侧较新")},
        {apptheme::DiffColorRole::Conflict, i18n::tr("冲突项")},
        {apptheme::DiffColorRole::MinorDiff, i18n::tr("次要差异")},
        {apptheme::DiffColorRole::Moved, i18n::tr("移动代码块")}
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
        preview->setToolTip(i18n::tr("点击选择差异高亮色"));
        preview->installEventFilter(this);
        QPushButton* sw = new QPushButton(swatchCell);
        sw->setObjectName(QStringLiteral("settingsDiffColor_%1").arg(i));
        sw->setProperty("hexSwatch", true);
        sw->setToolTip(i18n::tr("点击选择差异高亮色"));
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
    QPushButton* resetPaletteBtn = new QPushButton(i18n::tr("恢复默认调色盘"), paletteCard);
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
    addNav(i18n::tr("外观与主题"), i18n::tr("theme dark light accent language menu smooth scroll 浅色 深色 主题 语言 菜单 滚动 调色盘"), apptheme::IconId::Sun, appearancePage);

    // 2. 对比字体与视口
    QWidget* fontPage = new QWidget(this);
    fontPage->setObjectName(QStringLiteral("settingsFontPage"));
    QVBoxLayout* fontLayout = new QVBoxLayout(fontPage);
    fontLayout->setContentsMargins(16, 12, 16, 12);
    fontLayout->setSpacing(12);

    QVBoxLayout* fontCardLayout = nullptr;
    QWidget* fontCard = makeCard(i18n::tr("等宽对比字体与字号"), fontPage, &fontCardLayout);
    QFormLayout* fontForm = new QFormLayout();
    fontForm->setSpacing(10);

    monoFamilyCombo_->setObjectName(QStringLiteral("settingsMonoFamily"));
    monoFamilyCombo_->addItem(i18n::tr("自动推荐（Cascadia Mono 优先）"), QString());
    const QString savedFam = apptheme::monoFontFamily();
    if (!savedFam.isEmpty()) {
        monoFamilyCombo_->addItem(savedFam, savedFam);
        monoFamilyCombo_->setCurrentIndex(1);
    } else {
        monoFamilyCombo_->setCurrentIndex(0);
    }
    monoFamilyCombo_->setAccessibleName(i18n::tr("等宽字体族"));
    fontForm->addRow(i18n::tr("等宽字体："), monoFamilyCombo_);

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
    fontForm->addRow(i18n::tr("字体大小："), sizeRow);
    fontCardLayout->addLayout(fontForm);
    fontLayout->addWidget(fontCard);

    QVBoxLayout* previewCardLayout = nullptr;
    QWidget* previewCard = makeCard(i18n::tr("实时代码与十六进制预览"), fontPage, &previewCardLayout);
    fontPreview_->setObjectName(QStringLiteral("settingsFontPreview"));
    fontPreview_->setReadOnly(true);
    fontPreview_->setMaximumHeight(130);
    fontPreview_->setPlainText(i18n::tr("00000000  4D 5A 90 00 03 00 00 00  04 00 00 00 FF FF 00 00  |MZ..............|\n"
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
    addNav(i18n::tr("对比字体与视口"), i18n::tr("font mono size preview 字体 等宽 字号 视口"), apptheme::IconId::TextCompare, fontPage);

    // 3. 启动页与路由
    QWidget* startupPage = new QWidget(this);
    startupPage->setObjectName(QStringLiteral("settingsStartupTab"));
    QVBoxLayout* startupLayout = new QVBoxLayout(startupPage);
    startupLayout->setContentsMargins(16, 12, 16, 12);
    startupLayout->setSpacing(12);

    QVBoxLayout* startupCardLayout = nullptr;
    QWidget* startupCard = makeCard(i18n::tr("启动页与智能路由"), startupPage, &startupCardLayout);
    QFormLayout* startupForm = new QFormLayout();
    startupForm->setSpacing(10);
    startupCombo_->setObjectName(QStringLiteral("settingsStartupPage"));
    startupCombo_->addItem(i18n::tr("主页（默认）"), workflowid::id(workflowid::kHome));
    startupCombo_->addItem(i18n::tr("二进制比较"), workflowid::id(workflowid::kBinary));
    startupCombo_->addItem(i18n::tr("文本比较"), workflowid::id(workflowid::kText));
    startupCombo_->addItem(i18n::tr("文件夹比较"), workflowid::id(workflowid::kFolder));
    const int startupIndex = startupCombo_->findData(apptheme::startupPage());
    startupCombo_->setCurrentIndex(startupIndex >= 0 ? startupIndex : 0);
    startupCombo_->setAccessibleName(i18n::tr("默认启动页"));
    startupCombo_->setToolTip(i18n::tr("无命令行参数直接打开 Compare 时进入的默认页面。"));
    startupForm->addRow(i18n::tr("默认启动页："), startupCombo_);
    startupCardLayout->addLayout(startupForm);
    startupCardLayout->addWidget(makeDivider(startupCard));
    singleInstanceCheck_ = new ToggleSwitch(startupCard);
    singleInstanceCheck_->setObjectName(QStringLiteral("settingsSingleInstance"));
    singleInstanceCheck_->setChecked(apptheme::singleInstance());
    singleInstanceCheck_->setToolTip(i18n::tr("开启后，从资源管理器右键或外部命令发起对比时，默认在已有窗口新建标签页。"));
    startupCardLayout->addWidget(makeSettingRow(
        i18n::tr("单实例标签复用"),
        i18n::tr("从资源管理器右键或外部命令再次打开时，优先在现有主窗口新建标签"),
        singleInstanceCheck_, startupCard));
    startupCardLayout->addWidget(makeDivider(startupCard));
    autoReloadCheck_ = new ToggleSwitch(startupCard);
    autoReloadCheck_->setObjectName(QStringLiteral("settingsAutoReloadExternal"));
    autoReloadCheck_->setChecked(settingsstore::readAutoReloadExternalChanges());
    autoReloadCheck_->setToolTip(i18n::tr("开启后，监听的文件或文件夹在外部变化且当前无未保存编辑时自动静默刷新；存在未保存编辑时始终通过顶部横幅提醒。"));
    startupCardLayout->addWidget(makeSettingRow(
        i18n::tr("外部修改时自动静默重新加载"),
        i18n::tr("实时监听打开的文件与文件夹：无未保存修改时自动刷新，有未保存修改时横幅提醒"),
        autoReloadCheck_, startupCard));
    QLabel* routeHint = new QLabel(
        i18n::tr("从命令行、资源管理器右键或拖放两个文件时，Compare 会依据「格式与归档规则」自动路由到对应比较视图。"),
        startupCard);
    routeHint->setProperty("role", QStringLiteral("mutedHint"));
    routeHint->setWordWrap(true);
    startupCardLayout->addWidget(routeHint);
    startupLayout->addWidget(startupCard);

    QVBoxLayout* defaultsCardLayout = nullptr;
    QWidget* defaultsCard = makeCard(i18n::tr("工作流会话默认模板"), startupPage, &defaultsCardLayout);
    defaultsCard->setObjectName(QStringLiteral("settingsSessionDefaultsCard"));
    QHBoxLayout* defaultsTop = new QHBoxLayout();
    QLabel* defaultsHint = new QLabel(
        i18n::tr("在任意比较页菜单中执行「将当前规则设为新建默认值」后，后续新建同类会话将自动套用这些规则。"),
        defaultsCard);
    defaultsHint->setWordWrap(true);
    clearAllDefaultsBtn_ = new QPushButton(i18n::tr("清空全部默认模板"), defaultsCard);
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
    defaultsTable_->setHorizontalHeaderLabels({i18n::tr("工作流类型"), i18n::tr("默认模板状态"), i18n::tr("操作")});
    defaultsTable_->setSelectionMode(QAbstractItemView::NoSelection);
    defaultsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    defaultsTable_->setAlternatingRowColors(true);
    defaultsTable_->verticalHeader()->setVisible(false);
    defaultsTable_->verticalHeader()->setDefaultSectionSize(36);
    defaultsTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    defaultsTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    defaultsTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    defaultsCardLayout->addWidget(defaultsTable_, 1);
    refreshSessionDefaultsTable();
    startupLayout->addWidget(defaultsCard, 1);
    addNav(i18n::tr("启动页与路由"), i18n::tr("startup instance reload default template 启动 单实例 重载 默认 模板"), apptheme::IconId::Home, startupPage);

    // 4. 格式与归档规则
    QWidget* formatPage = new QWidget(this);
    formatPage->setObjectName(QStringLiteral("settingsFormatPage"));
    QVBoxLayout* formatLayout = new QVBoxLayout(formatPage);
    formatLayout->setContentsMargins(16, 12, 16, 12);
    formatLayout->setSpacing(10);

    QHBoxLayout* formatCommands = new QHBoxLayout();
    QLabel* formatSummary = new QLabel(
        i18n::tr("管理文件格式启用状态与自定义扩展名掩码（空格或分号分隔，同时驱动界面与命令行智能路由）。"),
        formatPage);
    formatSummary->setObjectName(QStringLiteral("settingsFormatSummary"));
    formatSummary->setWordWrap(true);
    QPushButton* resetFormatsButton = new QPushButton(i18n::tr("恢复默认"), formatPage);
    resetFormatsButton->setObjectName(QStringLiteral("settingsFormatReset"));
    resetFormatsButton->setIcon(apptheme::icon(apptheme::IconId::Reset));
    resetFormatsButton->setToolTip(i18n::tr("将格式启用状态和自定义扩展名掩码恢复为内置默认值，保存后生效。"));
    formatCommands->addWidget(formatSummary, 1);
    formatCommands->addWidget(resetFormatsButton);
    formatLayout->addLayout(formatCommands);

    QTableWidget* formatTable = new QTableWidget(formatPage);
    formatTable->setObjectName(QStringLiteral("settingsFormatTable"));
    formatTable->setFrameShape(QFrame::NoFrame);
    formatTable->setMinimumHeight(220);
    formatTable->setColumnCount(4);
    formatTable->setHorizontalHeaderLabels({
        i18n::tr("启用"), i18n::tr("格式"), i18n::tr("后缀匹配"), i18n::tr("目标视图")
    });
    formatTable->setRowCount(0);
    formatTable->setSelectionMode(QAbstractItemView::NoSelection);
    formatTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    formatTable->setWordWrap(false);
    formatTable->setAlternatingRowColors(true);
    formatTable->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    formatTable->horizontalHeader()->setStretchLastSection(false);
    formatTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    formatTable->setColumnWidth(0, 52);
    formatTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
    formatTable->setColumnWidth(1, 200);
    formatTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    formatTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Interactive);
    formatTable->setColumnWidth(3, 132);
    formatTable->verticalHeader()->setDefaultSectionSize(38);
    formatTable->verticalHeader()->setVisible(false);

    const QVector<formatregistry::Rule> formatRules = formatregistry::rules();
    for (const formatregistry::Rule& rule : formatRules) {
        const int row = formatTable->rowCount();
        formatTable->insertRow(row);
        auto* nameItem = new QTableWidgetItem(rule.name);
        nameItem->setToolTip(
            i18n::tr("%1（分类：%2 · 优先级：%3）\n%4")
                .arg(rule.name, rule.category)
                .arg(rule.priority)
                .arg(rule.capability));
        formatTable->setItem(row, 1, nameItem);
        auto* maskWrap = new QWidget(formatTable);
        auto* maskLay = new QHBoxLayout(maskWrap);
        maskLay->setContentsMargins(4, 5, 4, 5);
        auto* maskEdit = new QLineEdit(rule.masks.join(QLatin1Char(' ')), maskWrap);
        maskEdit->setObjectName(QStringLiteral("formatMasks_") + rule.id);
        maskEdit->setCursorPosition(0);
        if (rule.id == QLatin1String("binary")) {
            maskEdit->setReadOnly(true);
            maskEdit->setToolTip(i18n::tr("未匹配其他格式时，默认以二进制比较打开全部文件 (*)。"));
        } else {
            maskEdit->setPlaceholderText(i18n::tr("例如：*.csv *.tsv *.custom"));
            maskEdit->setToolTip(i18n::tr("以空格或分号分隔通配符掩码；留空将恢复内置默认值。"));
        }
        maskLay->addWidget(maskEdit);
        formatTable->setCellWidget(row, 2, maskWrap);
        formatMaskEdits_.append(maskEdit);
        auto* viewItem = new QTableWidgetItem(rule.targetView);
        viewItem->setToolTip(rule.targetView + i18n::tr("；手动指定：")
            + (rule.manuallySelectable ? i18n::tr("是") : i18n::tr("否"))
            + QStringLiteral("\n") + rule.capability);
        formatTable->setItem(row, 3, viewItem);

        QWidget* checkCell = new QWidget(formatTable);
        QHBoxLayout* checkLayout = new QHBoxLayout(checkCell);
        checkLayout->setContentsMargins(0, 0, 0, 0);
        checkLayout->setAlignment(Qt::AlignCenter);
        QCheckBox* enabled = new ToggleSwitch(checkCell);
        enabled->setObjectName(QStringLiteral("formatEnabled_") + rule.id);
        enabled->setChecked(rule.enabled);
        enabled->setAccessibleDescription(
            i18n::tr("启用或禁用「%1」的新建会话入口。").arg(rule.name));
        checkLayout->addWidget(enabled);
        formatTable->setCellWidget(row, 0, checkCell);
        formatChecks_.append(enabled);
        formatIds_.append(rule.id);
    }
    formatLayout->addWidget(formatTable, 1);
    connect(resetFormatsButton, &QPushButton::clicked,
            this, &SettingsDialog::resetFormatChecks);
    addNav(i18n::tr("格式与归档规则"), i18n::tr("format mask ext route archive 后缀 格式 归档 路由 掩码"), apptheme::IconId::ArchiveCompare, formatPage);

    // 5. 快捷键编辑器（冲突检测 + 重置）
    QWidget* shortcutsPage = new QWidget(this);
    shortcutsPage->setObjectName(QStringLiteral("settingsShortcutsPage"));
    QVBoxLayout* scLayout = new QVBoxLayout(shortcutsPage);
    scLayout->setContentsMargins(16, 12, 16, 12);
    scLayout->setSpacing(10);

    QHBoxLayout* scHeader = new QHBoxLayout;
    QLabel* scTitle = new QLabel(i18n::tr("快捷键编辑器（点击单元格录入新按键，自动检测冲突）"), shortcutsPage);
    scTitle->setProperty("role", QStringLiteral("mutedHint"));
    scTitle->setWordWrap(true);
    QPushButton* resetScBtn = new QPushButton(i18n::tr("恢复默认快捷键"), shortcutsPage);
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
    shortcutTable_->setHorizontalHeaderLabels({i18n::tr("功能"), i18n::tr("当前快捷键"), i18n::tr("默认值")});
    shortcutTable_->verticalHeader()->setVisible(false);
    shortcutTable_->verticalHeader()->setDefaultSectionSize(36);
    shortcutTable_->setAlternatingRowColors(true);
    shortcutTable_->setSelectionMode(QAbstractItemView::NoSelection);
    shortcutTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    shortcutTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    shortcutTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    shortcutTable_->setColumnWidth(1, 168);
    shortcutTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    shortcutTable_->setColumnWidth(2, 118);

    const QVector<apptheme::ShortcutEntry> scDefs = apptheme::shortcutDefinitions();
    shortcutTable_->setRowCount(scDefs.size());
    for (int i = 0; i < scDefs.size(); ++i) {
        const auto& def = scDefs.at(i);
        shortcutTable_->setItem(i, 0, new QTableWidgetItem(def.label));
        auto* editWrap = new QWidget(shortcutTable_);
        auto* editLay = new QHBoxLayout(editWrap);
        editLay->setContentsMargins(4, 4, 4, 4);
        auto* edit = new QKeySequenceEdit(QKeySequence(apptheme::customShortcut(def.id)), editWrap);
        edit->setObjectName(QStringLiteral("shortcutEdit_") + def.id);
        connect(edit, &QKeySequenceEdit::keySequenceChanged, this, &SettingsDialog::checkShortcutConflicts);
        editLay->addWidget(edit);
        shortcutTable_->setCellWidget(i, 1, editWrap);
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
    addNav(i18n::tr("快捷键"), i18n::tr("shortcut keybind hotkey 快捷键 按键"), apptheme::IconId::Keyboard, shortcutsPage);

    // 6. 工具集成与配置包
    integrationPage_ = new SettingsIntegrationPage(this);
    connect(integrationPage_, &SettingsIntegrationPage::bundleImported, this, [this]() {
        reloadFromPreferences();
        PreferencesBus::instance().notifyAllChanged();
    });
    addNav(i18n::tr("工具集成与配置"), i18n::tr("git explorer portable bundle converter 集成 右键 便携 配置包 转换器"), apptheme::IconId::Settings, integrationPage_);

    connect(navList_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row == 1) {
            ensureFontFamiliesLoaded();
        }
        if (row >= 0 && row < pageStack_->count()) {
            pageStack_->setCurrentIndex(row);
        }
    });
    navList_->setCurrentRow(0);

    navSearchEdit_ = new QLineEdit(this);
    navSearchEdit_->setObjectName(QStringLiteral("settingsNavSearchEdit"));
    navSearchEdit_->setPlaceholderText(i18n::tr("搜索设置项..."));
    navSearchEdit_->setClearButtonEnabled(true);
    connect(navSearchEdit_, &QLineEdit::textChanged, this, [this](const QString& text) {
        const QString needle = text.trimmed().toLower();
        int firstVisible = -1;
        for (int i = 0; i < navList_->count(); ++i) {
            const bool match = needle.isEmpty() || navKeywords_.value(i).contains(needle);
            if (QListWidgetItem* item = navList_->item(i)) {
                item->setHidden(!match);
            }
            if (match && firstVisible < 0) firstVisible = i;
        }
        const int cur = navList_->currentRow();
        if (firstVisible >= 0 && (cur < 0 || (navList_->item(cur) && navList_->item(cur)->isHidden()))) {
            navList_->setCurrentRow(firstVisible);
        }
    });

    auto* navCol = new QWidget(this);
    navCol->setFixedWidth(224);
    auto* navColLay = new QVBoxLayout(navCol);
    navColLay->setContentsMargins(8, 10, 8, 8);
    navColLay->setSpacing(6);
    navColLay->addWidget(navSearchEdit_);
    navList_->setFixedWidth(208);
    navColLay->addWidget(navList_, 1);

    QDialogButtonBox* buttons = new QDialogButtonBox(
        QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    buttons->setObjectName(QStringLiteral("settingsButtons"));
    QPushButton* saveButton = buttons->button(QDialogButtonBox::Save);
    saveButton->setText(i18n::tr("保存"));
    saveButton->setProperty("primaryAction", true);
    if (QStyle* st = saveButton->style()) {
        st->unpolish(saveButton);
        st->polish(saveButton);
    }
    saveButton->update();
    saveButton->setDefault(true);
    buttons->button(QDialogButtonBox::Cancel)->setText(i18n::tr("取消"));

    QHBoxLayout* body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    body->addWidget(navCol);
    QFrame* sep = new QFrame(this);
    sep->setFrameShape(QFrame::VLine);
    sep->setFrameShadow(QFrame::Plain);
    body->addWidget(sep);
    body->addWidget(pageStack_, 1);

    auto* bottomDivider = new QFrame(this);
    bottomDivider->setFrameShape(QFrame::HLine);
    bottomDivider->setFrameShadow(QFrame::Plain);

    auto* buttonsWrap = new QWidget(this);
    auto* buttonsRow = new QHBoxLayout(buttonsWrap);
    buttonsRow->setContentsMargins(16, 10, 16, 12);
    auto* settingsHelpBtn = new QToolButton(buttonsWrap);
    settingsHelpBtn->setObjectName(QStringLiteral("settingsHelpButton"));
    settingsHelpBtn->setIcon(apptheme::icon(apptheme::IconId::Help));
    settingsHelpBtn->setIconSize(QSize(15, 15));
    settingsHelpBtn->setFixedSize(28, 28);
    settingsHelpBtn->setAutoRaise(true);
    settingsHelpBtn->setToolTip(i18n::tr("查看当前设置页的帮助说明 (F1)"));
    settingsHelpBtn->setAccessibleName(i18n::tr("设置帮助"));
    auto resolveSettingsHelpTarget = [this]() -> QPair<QString, QString> {
        const int row = navList_ ? navList_->currentRow() : 0;
        const helpcontent::HelpTarget dest = helpcontent::targetForSettingsTab(row);
        return qMakePair(dest.topicId, dest.anchor);
    };
    connect(settingsHelpBtn, &QToolButton::clicked, this, [resolveSettingsHelpTarget]() {
        const auto dest = resolveSettingsHelpTarget();
        PreferencesBus::instance().requestHelp(dest.first, dest.second);
    });
    PreferencesBus::bindHelpShortcut(this, resolveSettingsHelpTarget);
    buttonsRow->addWidget(settingsHelpBtn);
    buttonsRow->addStretch(1);
    buttonsRow->addWidget(buttons);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(body, 1);
    layout->addWidget(bottomDivider);
    layout->addWidget(buttonsWrap);

    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
}
