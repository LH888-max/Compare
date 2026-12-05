#include "settingsdialog.h"

#include "apptheme.h"
#include "formatregistry.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextBrowser>
#include <QHBoxLayout>
#include <QVBoxLayout>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QTextBrowser* informationPage(const QString& html,
                              const QString& objectName,
                              QWidget* parent)
{
    QTextBrowser* page = new QTextBrowser(parent);
    page->setObjectName(objectName);
    page->setOpenExternalLinks(false);
    page->setHtml(html);
    return page;
}

} // namespace

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent),
      themeCombo_(new QComboBox(this)),
      accentCombo_(new QComboBox(this)),
      startupCombo_(new QComboBox(this)),
      classicMenuCheck_(new QCheckBox(text("常驻经典菜单栏（在标题栏下方始终显示完整菜单）"), this))
{
    setObjectName(QStringLiteral("settingsDialog"));
    setWindowTitle(text("设置"));
    resize(960, 560);
    setMinimumSize(760, 460);
    setAttribute(Qt::WA_DeleteOnClose);

    QLabel* title = new QLabel(text("设置"), this);
    title->setObjectName(QStringLiteral("settingsTitle"));
    title->setProperty("dialogTitle", true);
    QLabel* summary = new QLabel(
        text("这里只显示当前版本真实可用的设置；未实现的选项不会伪装成可配置。"), this);
    summary->setObjectName(QStringLiteral("settingsSummary"));
    summary->setWordWrap(true);

    QWidget* appearancePage = new QWidget(this);
    appearancePage->setObjectName(QStringLiteral("settingsAppearancePage"));
    QVBoxLayout* appearanceLayout = new QVBoxLayout(appearancePage);
    appearanceLayout->setContentsMargins(16, 16, 16, 16);
    appearanceLayout->setSpacing(12);

    QFrame* themeCard = new QFrame(appearancePage);
    themeCard->setObjectName(QStringLiteral("settingsThemeCard"));
    themeCard->setProperty("surfacePane", true);
    QVBoxLayout* themeCardLayout = new QVBoxLayout(themeCard);
    themeCardLayout->setContentsMargins(14, 12, 14, 14);
    themeCardLayout->setSpacing(10);
    QLabel* themeHeader = new QLabel(text("界面主题"), themeCard);
    themeHeader->setProperty("paneHeader", true);
    themeCardLayout->addWidget(themeHeader);
    QFormLayout* themeForm = new QFormLayout();
    themeForm->setSpacing(10);
    themeCombo_->setObjectName(QStringLiteral("settingsThemeMode"));
    themeCombo_->addItem(text("跟随 Windows 系统（自动）"), QStringLiteral("system"));
    themeCombo_->addItem(text("现代浅色（Fluent Light）"), QStringLiteral("light"));
    themeCombo_->addItem(text("现代深色（Fluent Dark）"), QStringLiteral("dark"));
    const QString savedMode = apptheme::modeKey(apptheme::currentMode());
    const int modeIndex = themeCombo_->findData(savedMode);
    themeCombo_->setCurrentIndex(modeIndex >= 0 ? modeIndex : 0);
    themeCombo_->setAccessibleName(text("界面主题模式"));
    themeCombo_->setToolTip(text("切换浅色、深色或跟随系统主题，保存后立即生效。"));
    themeForm->addRow(text("主题模式："), themeCombo_);

    accentCombo_->setObjectName(QStringLiteral("settingsAccentMode"));
    accentCombo_->addItem(text("品牌湛蓝（默认）"), QStringLiteral("brand"));
    accentCombo_->addItem(text("跟随 Windows 系统强调色"), QStringLiteral("system"));
    const QString savedAccent = apptheme::accentModeKey(apptheme::currentAccentMode());
    const int accentIndex = accentCombo_->findData(savedAccent);
    accentCombo_->setCurrentIndex(accentIndex >= 0 ? accentIndex : 0);
    accentCombo_->setAccessibleName(text("强调色模式"));
    accentCombo_->setToolTip(text("选择品牌湛蓝或跟随 Windows 11 系统强调色。"));
    themeForm->addRow(text("强调色："), accentCombo_);

    startupCombo_->setObjectName(QStringLiteral("settingsStartupPage"));
    startupCombo_->addItem(text("现代主页（默认）"), QStringLiteral("home"));
    startupCombo_->addItem(text("二进制比较"), QStringLiteral("binary"));
    startupCombo_->addItem(text("文本比较"), QStringLiteral("text"));
    startupCombo_->addItem(text("文件夹比较"), QStringLiteral("folder"));
    const int startupIndex = startupCombo_->findData(apptheme::startupPage());
    startupCombo_->setCurrentIndex(startupIndex >= 0 ? startupIndex : 0);
    startupCombo_->setAccessibleName(text("默认启动页"));
    startupCombo_->setToolTip(text("无命令行参数直接打开 Compare 时进入的默认页面。"));
    themeForm->addRow(text("启动页："), startupCombo_);

    classicMenuCheck_->setObjectName(QStringLiteral("settingsClassicMenu"));
    classicMenuCheck_->setChecked(apptheme::classicMenu());
    classicMenuCheck_->setAccessibleName(text("常驻经典菜单栏"));
    classicMenuCheck_->setToolTip(text("默认在标题栏左上角提供紧凑 ≡ 菜单，按 Alt 可临时呼出，勾选后始终固定显示完整菜单栏。"));
    themeForm->addRow(text("菜单栏："), classicMenuCheck_);

    QLabel* themeHint = new QLabel(
        text("支持 Windows 11 原生深浅标题栏、高分屏矢量图标、系统强调色与主比较区双主题适配。"),
        themeCard);
    themeHint->setWordWrap(true);
    themeForm->addRow(QString(), themeHint);
    themeCardLayout->addLayout(themeForm);
    appearanceLayout->addWidget(themeCard);

    QLabel* appearanceBoundary = new QLabel(
        text("界面字体：Microsoft YaHei UI / Segoe UI；等宽代码与 Hex 字体：Cascadia Mono / JetBrains Mono / Consolas 回退。\n"
             "逐项差异配色微调面板将在后续外观卡片更新中提供。"),
        appearancePage);
    appearanceBoundary->setObjectName(QStringLiteral("settingsAppearanceBoundary"));
    appearanceBoundary->setWordWrap(true);
    appearanceLayout->addWidget(appearanceBoundary);
    appearanceLayout->addStretch();

    QTabWidget* tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("settingsTabs"));
    tabs->addTab(appearancePage, text("外观"));
    QWidget* formatPage = new QWidget(this);
    formatPage->setObjectName(QStringLiteral("settingsFormatPage"));
    QVBoxLayout* formatLayout = new QVBoxLayout(formatPage);
    QLabel* formatSummary = new QLabel(
        text("这里登记当前版本真实可用的文件格式和归档类型。取消启用只影响新建会话入口，已打开的会话不会被强制关闭；后缀 mask 不等于已经实现全部格式。"),
        formatPage);
    formatSummary->setObjectName(QStringLiteral("settingsFormatSummary"));
    formatSummary->setWordWrap(true);
    formatLayout->addWidget(formatSummary);

    QHBoxLayout* formatCommands = new QHBoxLayout();
    QPushButton* resetFormatsButton = new QPushButton(text("恢复默认"), formatPage);
    resetFormatsButton->setObjectName(QStringLiteral("settingsFormatReset"));
    resetFormatsButton->setIcon(apptheme::icon(apptheme::IconId::Reset));
    resetFormatsButton->setToolTip(text("将格式启用状态恢复为内置默认值，保存后生效。"));
    resetFormatsButton->setAccessibleDescription(
        text("将格式启用状态恢复为内置默认值，保存后生效。"));
    formatCommands->addWidget(resetFormatsButton);
    formatCommands->addStretch();
    formatLayout->addLayout(formatCommands);

    QTableWidget* formatTable = new QTableWidget(formatPage);
    formatTable->setObjectName(QStringLiteral("settingsFormatTable"));
    formatTable->setColumnCount(7);
    formatTable->setHorizontalHeaderLabels({
        text("启用"), text("分类"), text("格式"), text("后缀 mask"),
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

    QLabel* formatBoundary = new QLabel(
        text("当前阶段不提供内容转换编辑器，也不把 ZIP/ZIP64 之外的归档后缀宣称为可用；Excel、7z、RAR、TAR、远程/VFS 等能力需在后续版本逐项验证。"),
        formatPage);
    formatBoundary->setObjectName(QStringLiteral("settingsFormatBoundary"));
    formatBoundary->setWordWrap(true);
    formatLayout->addWidget(formatBoundary);
    tabs->addTab(formatPage, text("格式与归档"));
    connect(resetFormatsButton, &QPushButton::clicked,
            this, &SettingsDialog::resetFormatChecks);
    tabs->addTab(informationPage(
        text("<h2>快捷键</h2>"
             "<p>当前版本使用固定快捷键，避免界面提示与真实行为不一致。</p>"
             "<table border='1' cellspacing='0' cellpadding='5'>"
             "<tr><th>键</th><th>操作</th></tr>"
             "<tr><td>F5 / Esc</td><td>开始或重新比较 / 取消运行任务</td></tr>"
             "<tr><td>F7 / F8</td><td>上一处 / 下一处差异</td></tr>"
             "<tr><td>Ctrl+F</td><td>查找</td></tr>"
             "<tr><td>Ctrl+Shift+0…9 / Ctrl+0…9</td><td>切换 / 转到 Text 编号书签</td></tr>"
             "<tr><td>Ctrl+Shift+P</td><td>查看二进制差异报告</td></tr>"
             "</table><p><b>边界：</b>快捷键编辑与冲突检测尚未实现。</p>"),
        QStringLiteral("settingsShortcutsInformation"), tabs), text("快捷键"));
    tabs->addTab(informationPage(
        text("<h2>报告与打印</h2>"
             "<p><b>二进制比较：</b>HTML、JSON、CSV。</p>"
             "<p><b>文本、文件夹、表格、版本、媒体、注册表：</b>CSV。</p>"
             "<p><b>ZIP/ZIP64：</b>JSON；图像保存 PNG 差异图。</p>"
             "<p>导出范围由各工作流按钮提示说明。当前没有统一打印总线，打印入口不会冒充可用。</p>"),
        QStringLiteral("settingsReportInformation"), tabs), text("报告"));

    QDialogButtonBox* buttons = new QDialogButtonBox(
        QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    buttons->setObjectName(QStringLiteral("settingsButtons"));
    buttons->button(QDialogButtonBox::Save)->setText(text("保存"));
    buttons->button(QDialogButtonBox::Cancel)->setText(text("取消"));

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->addWidget(title);
    layout->addWidget(summary);
    layout->addWidget(tabs, 1);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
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
