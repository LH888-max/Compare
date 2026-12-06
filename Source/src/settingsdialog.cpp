#include "settingsdialog.h"

#include "apptheme.h"
#include "formatregistry.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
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
    }
    if (outLayout) *outLayout = layout;
    return card;
}

QWidget* shortcutCard(const QString& title,
                      const QVector<QPair<QString, QString>>& rows,
                      QWidget* parent)
{
    QVBoxLayout* cardLayout = nullptr;
    QFrame* card = makeCard(title, parent, &cardLayout);
    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    QGridLayout* grid = new QGridLayout();
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(8);
    for (int i = 0; i < rows.size(); ++i) {
        QLabel* keyCap = new QLabel(rows.at(i).first, card);
        keyCap->setStyleSheet(QStringLiteral(
            "QLabel { background: %1; border: 1px solid %2; border-radius: 5px; "
            "padding: 2px 8px; color: %3; font-weight: 600; }")
            .arg(tk.sunken.name(), tk.borderStrong.name(), tk.textPrimary.name()));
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
      classicMenuCheck_(new QCheckBox(text("常驻经典菜单栏（在标题栏下方始终显示完整菜单）"), this)),
      monoFamilyCombo_(new QComboBox(this)),
      monoSizeSlider_(new QSlider(Qt::Horizontal, this)),
      monoSizeLabel_(new QLabel(this)),
      fontPreview_(new QPlainTextEdit(this))
{
    setObjectName(QStringLiteral("settingsDialog"));
    setWindowTitle(text("设置"));
    resize(960, 580);
    setMinimumSize(760, 480);
    setAttribute(Qt::WA_DeleteOnClose);

    navList_->setObjectName(QStringLiteral("settingsNav"));
    navList_->setFixedWidth(176);
    navList_->setFrameShape(QFrame::NoFrame);
    navList_->setIconSize(QSize(16, 16));
    navList_->setSpacing(3);
    pageStack_->setObjectName(QStringLiteral("settingsPages"));

    const auto addNav = [this](const QString& label, apptheme::IconId icon, QWidget* page) {
        QListWidgetItem* item = new QListWidgetItem(apptheme::icon(icon), label, navList_);
        item->setSizeHint(QSize(0, 34));
        navList_->addItem(item);
        pageStack_->addWidget(page);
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
    themeCombo_->addItem(text("现代浅色（Fluent Light）"), QStringLiteral("light"));
    themeCombo_->addItem(text("现代深色（Fluent Dark）"), QStringLiteral("dark"));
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

    classicMenuCheck_->setObjectName(QStringLiteral("settingsClassicMenu"));
    classicMenuCheck_->setChecked(apptheme::classicMenu());
    classicMenuCheck_->setAccessibleName(text("常驻经典菜单栏"));
    classicMenuCheck_->setToolTip(
        text("默认在标题栏左上角提供紧凑 ≡ 菜单，按 Alt 可临时呼出，勾选后始终固定显示完整菜单栏。"));
    themeForm->addRow(text("菜单栏："), classicMenuCheck_);
    themeCardLayout->addLayout(themeForm);
    appearanceLayout->addWidget(themeCard);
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
    for (const QString& fam : preferred) {
        if (allFamilies.contains(fam, Qt::CaseInsensitive)) {
            monoFamilyCombo_->addItem(fam, fam);
        }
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
    monoSizeSlider_->setRange(9, 14);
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
    startupLayout->addStretch(1);
    addNav(text("启动页与路由"), apptheme::IconId::Home, startupPage);

    // 4. 格式与归档规则
    QWidget* formatPage = new QWidget(this);
    formatPage->setObjectName(QStringLiteral("settingsFormatPage"));
    QVBoxLayout* formatLayout = new QVBoxLayout(formatPage);
    formatLayout->setContentsMargins(16, 12, 16, 12);
    formatLayout->setSpacing(10);

    QHBoxLayout* formatCommands = new QHBoxLayout();
    QLabel* formatSummary = new QLabel(
        text("管理当前版本支持的文件格式与归档路由规则；禁用某格式仅影响新建会话入口，不关闭已打开会话。"),
        formatPage);
    formatSummary->setObjectName(QStringLiteral("settingsFormatSummary"));
    formatSummary->setWordWrap(true);
    QPushButton* resetFormatsButton = new QPushButton(text("恢复默认"), formatPage);
    resetFormatsButton->setObjectName(QStringLiteral("settingsFormatReset"));
    resetFormatsButton->setIcon(apptheme::icon(apptheme::IconId::Reset));
    resetFormatsButton->setToolTip(text("将格式启用状态恢复为内置默认值，保存后生效。"));
    formatCommands->addWidget(formatSummary, 1);
    formatCommands->addWidget(resetFormatsButton);
    formatLayout->addLayout(formatCommands);

    QTableWidget* formatTable = new QTableWidget(formatPage);
    formatTable->setObjectName(QStringLiteral("settingsFormatTable"));
    formatTable->setFrameShape(QFrame::NoFrame);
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
        formatTable->setItem(row, 3, new QTableWidgetItem(rule.masks.join(QLatin1Char(' '))));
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

    // 5. 快捷键参考
    QWidget* shortcutsPage = new QWidget(this);
    shortcutsPage->setObjectName(QStringLiteral("settingsShortcutsPage"));
    QGridLayout* scGrid = new QGridLayout(shortcutsPage);
    scGrid->setContentsMargins(16, 12, 16, 12);
    scGrid->setSpacing(12);
    scGrid->addWidget(shortcutCard(text("全局与导航"), {
        {QStringLiteral("Ctrl+K"), text("打开全局命令面板（检索命令、会话与主题）")},
        {QStringLiteral("Ctrl+Tab / Ctrl+W"), text("切换 / 关闭当前比较标签页")},
        {QStringLiteral("F5 / Esc"), text("开始或重新比较 / 取消当前运行任务")},
        {QStringLiteral("F7 / F8"), text("跳转到上一处 / 下一处差异")},
        {QStringLiteral("Ctrl+M / Alt+Up"), text("在文件夹子会话中切换下一文件 / 返回上级文件夹")}
    }, shortcutsPage), 0, 0);
    scGrid->addWidget(shortcutCard(text("编辑、书签与导出"), {
        {QStringLiteral("Ctrl+F / Ctrl+G"), text("查找内容 / 跳转到指定行或偏移")},
        {QStringLiteral("Ctrl+S / Ctrl+P"), text("保存当前修改或会话 / 打印预览与导出 PDF")},
        {QStringLiteral("Ctrl+Shift+0…9"), text("切换文本比较编号书签")},
        {QStringLiteral("Ctrl+0…9"), text("跳转到对应编号书签")},
        {QStringLiteral("Alt"), text("临时呼出或收起顶部经典菜单栏")}
    }, shortcutsPage), 0, 1);
    scGrid->setRowStretch(1, 1);
    addNav(text("快捷键参考"), apptheme::IconId::Search, shortcutsPage);

    connect(navList_, &QListWidget::currentRowChanged,
            pageStack_, &QStackedWidget::setCurrentIndex);
    navList_->setCurrentRow(0);

    QDialogButtonBox* buttons = new QDialogButtonBox(
        QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    buttons->setObjectName(QStringLiteral("settingsButtons"));
    buttons->button(QDialogButtonBox::Save)->setText(text("保存"));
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
    fontPreview_->setStyleSheet(QStringLiteral("QPlainTextEdit { font-family: \"%1\"; font-size: %2pt; }")
                                .arg(previewFont.family())
                                .arg(pt));
}

void SettingsDialog::saveAppearanceSettings()
{
    if (themeCombo_) {
        apptheme::setMode(apptheme::parseMode(themeCombo_->currentData().toString()));
    }
    if (accentCombo_) {
        apptheme::setAccentMode(apptheme::parseAccentMode(accentCombo_->currentData().toString()));
    }
    if (startupCombo_) {
        apptheme::setStartupPage(startupCombo_->currentData().toString());
    }
    if (classicMenuCheck_) {
        apptheme::setClassicMenu(classicMenuCheck_->isChecked());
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
        formatregistry::setEnabled(formatIds_.at(index), formatChecks_.at(index)->isChecked());
    }
}

void SettingsDialog::resetFormatChecks()
{
    const QVector<formatregistry::Rule> defaults = formatregistry::defaultRules();
    for (int index = 0; index < formatChecks_.size() && index < formatIds_.size(); ++index) {
        for (const formatregistry::Rule& rule : defaults) {
            if (rule.id == formatIds_.at(index)) {
                formatChecks_.at(index)->setChecked(rule.defaultEnabled);
                break;
            }
        }
    }
}

void SettingsDialog::accept()
{
    saveAppearanceSettings();
    saveFormatSettings();
    QDialog::accept();
}
