#include "settingsintegrationpage.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "configbundle.h"
#include "externalconverter.h"
#include "externalconverterdialog.h"
#include "externaltoolconfig.h"
#include "settingsstore.h"
#include "toastwidget.h"
#include "i18n.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QShowEvent>
#include <QStandardPaths>
#include <QUrl>
#include <memory>
#include <QClipboard>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace {


QWidget* makeCard(const QString& title, QWidget* parent, QVBoxLayout** outLayout)
{
    auto* wrap = new QWidget(parent);
    auto* wrapLay = new QVBoxLayout(wrap);
    wrapLay->setContentsMargins(0, 0, 0, 0);
    wrapLay->setSpacing(6);
    if (!title.isEmpty()) {
        auto* header = new QLabel(title, wrap);
        header->setProperty("role", QStringLiteral("groupHeader"));
        wrapLay->addWidget(header);
    }
    auto* card = new QFrame(wrap);
    card->setProperty("unifiedGroup", true);
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(16, 12, 16, 12);
    layout->setSpacing(10);
    wrapLay->addWidget(card);
    if (outLayout) {
        *outLayout = layout;
    }
    return wrap;
}

} // namespace

SettingsIntegrationPage::SettingsIntegrationPage(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("settingsIntegrationPage"));
    QVBoxLayout* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 12);
    root->setSpacing(12);

    // Card 0: Portable Mode & Storage Status
    QVBoxLayout* portableLayout = nullptr;
    QWidget* portableCard = makeCard(i18n::tr("运行与存储模式（绿色便携模式）"), this, &portableLayout);
    portableCard->setObjectName(QStringLiteral("settingsPortableCard"));

    QHBoxLayout* portableHeaderRow = new QHBoxLayout();
    portableHeaderRow->setSpacing(8);
    portableStatusLabel_ = new QLabel(portableCard);
    portableStatusLabel_->setObjectName(QStringLiteral("settingsPortableModeStatusLabel"));
    portableStatusLabel_->setWordWrap(true);
    openPortableDirBtn_ = new QPushButton(i18n::tr("打开配置目录"), portableCard);
    openPortableDirBtn_->setObjectName(QStringLiteral("settingsOpenPortableDirBtn"));
    openPortableDirBtn_->setIcon(apptheme::icon(apptheme::IconId::Open));
    portableHeaderRow->addWidget(portableStatusLabel_, 1);
    portableHeaderRow->addWidget(openPortableDirBtn_, 0, Qt::AlignVCenter);
    portableLayout->addLayout(portableHeaderRow);

    portableDetailLabel_ = new QLabel(portableCard);
    portableDetailLabel_->setObjectName(QStringLiteral("settingsPortableModeDetailLabel"));
    portableDetailLabel_->setProperty("role", QStringLiteral("mutedHint"));
    portableDetailLabel_->setWordWrap(true);
    portableLayout->addWidget(portableDetailLabel_);
    root->addWidget(portableCard);

    // Card 1: Git One-Click Integration
    QVBoxLayout* gitLayout = nullptr;
    QWidget* gitCard = makeCard(i18n::tr("Git 一键集成（差异对比 / 冲突合并）"), this, &gitLayout);
    gitCard->setObjectName(QStringLiteral("settingsGitCard"));

    gitStatusLabel_ = new QLabel(gitCard);
    gitStatusLabel_->setObjectName(QStringLiteral("settingsGitStatusLabel"));
    gitStatusLabel_->setWordWrap(true);
    gitLayout->addWidget(gitStatusLabel_);

    gitDetailLabel_ = new QLabel(gitCard);
    gitDetailLabel_->setObjectName(QStringLiteral("settingsGitDetailLabel"));
    gitDetailLabel_->setWordWrap(true);
    gitDetailLabel_->setVisible(false);
    gitLayout->addWidget(gitDetailLabel_);

    gitDiffBtn_ = new QPushButton(i18n::tr("设为 Git 差异工具"), gitCard);
    gitDiffBtn_->setObjectName(QStringLiteral("settingsGitDiffBtn"));
    gitDiffBtn_->setToolTip(i18n::tr("配置 git difftool 使用 Compare 对比大师"));
    gitMergeBtn_ = new QPushButton(i18n::tr("设为 Git 合并工具"), gitCard);
    gitMergeBtn_->setObjectName(QStringLiteral("settingsGitMergeBtn"));
    gitMergeBtn_->setToolTip(i18n::tr("配置 git mergetool 使用 Compare 对比大师"));
    gitBothBtn_ = new QPushButton(i18n::tr("一键全部配置"), gitCard);
    gitBothBtn_->setObjectName(QStringLiteral("settingsGitBothBtn"));
    gitBothBtn_->setProperty("primaryAction", true);
    gitRemoveBtn_ = new QPushButton(i18n::tr("移除 Compare 对比大师配置"), gitCard);
    gitRemoveBtn_->setObjectName(QStringLiteral("settingsGitRemoveBtn"));
    gitRemoveBtn_->setProperty("dangerAction", true);
    QPushButton* refreshBtn = new QPushButton(i18n::tr("刷新检测"), gitCard);
    refreshBtn->setObjectName(QStringLiteral("settingsGitRefreshBtn"));

    auto* gitBtnsRow1 = new QHBoxLayout();
    gitBtnsRow1->setSpacing(8);
    gitBtnsRow1->addWidget(gitDiffBtn_);
    gitBtnsRow1->addWidget(gitMergeBtn_);
    gitBtnsRow1->addWidget(gitBothBtn_);
    gitBtnsRow1->addStretch(1);
    gitLayout->addLayout(gitBtnsRow1);

    auto* gitBtnsRow2 = new QHBoxLayout();
    gitBtnsRow2->setSpacing(8);
    gitBtnsRow2->addWidget(gitRemoveBtn_);
    gitBtnsRow2->addWidget(refreshBtn);
    gitBtnsRow2->addStretch(1);
    gitLayout->addLayout(gitBtnsRow2);
    root->addWidget(gitCard);

    // Card 1b: Windows Explorer & Win11 Top-Level Sparse MSIX Context Menu
    QVBoxLayout* explorerLayout = nullptr;
    QWidget* explorerCard = makeCard(
        i18n::tr("Windows 资源管理器右键菜单（支持 Win11 顶层菜单）"), this, &explorerLayout);
    explorerCard->setObjectName(QStringLiteral("settingsExplorerCard"));

    auto* explorerHint = new QLabel(
        i18n::tr("注册 Windows 资源管理器右键菜单（支持「选择左侧」「与左侧比较」「比较所选两项」「三方合并」）。"
             "Windows 11 可选「直接显示在顶层右键菜单」模式（需在系统设置中开启开发者模式）。"),
        explorerCard);
    explorerHint->setWordWrap(true);
    explorerLayout->addWidget(explorerHint);

    auto* explorerBtns = new QHBoxLayout();
    explorerClassicBtn_ = new QPushButton(i18n::tr("注册传统右键菜单"), explorerCard);
    explorerClassicBtn_->setObjectName(QStringLiteral("settingsExplorerClassicBtn"));
    explorerWin11Btn_ = new QPushButton(i18n::tr("注册 Win11 顶层右键菜单"), explorerCard);
    explorerWin11Btn_->setObjectName(QStringLiteral("settingsExplorerWin11Btn"));
    explorerRemoveBtn_ = new QPushButton(i18n::tr("卸载右键菜单"), explorerCard);
    explorerRemoveBtn_->setObjectName(QStringLiteral("settingsExplorerRemoveBtn"));
    explorerRemoveBtn_->setProperty("dangerAction", true);
    explorerBtns->addWidget(explorerClassicBtn_);
    explorerBtns->addWidget(explorerWin11Btn_);
    explorerBtns->addWidget(explorerRemoveBtn_);
    explorerBtns->addStretch(1);
    explorerLayout->addLayout(explorerBtns);

    explorerStatusLabel_ = new QLabel(explorerCard);
    explorerStatusLabel_->setObjectName(QStringLiteral("settingsExplorerStatusLabel"));
    explorerStatusLabel_->setWordWrap(true);
    explorerStatusLabel_->setVisible(false);
    explorerLayout->addWidget(explorerStatusLabel_);
    root->addWidget(explorerCard);

    // Card 2: Developer Tool CLI Snippets
    QVBoxLayout* snippetLayout = nullptr;
    QWidget* snippetCard = makeCard(i18n::tr("开发者工具集成模板（一键复制）"), this, &snippetLayout);
    snippetCard->setObjectName(QStringLiteral("settingsSnippetCard"));

    QHBoxLayout* snippetTop = new QHBoxLayout();
    snippetToolCombo_ = new QComboBox(snippetCard);
    snippetToolCombo_->setObjectName(QStringLiteral("settingsSnippetCombo"));
    snippetToolCombo_->addItem(i18n::tr("Git (.gitconfig)"), QStringLiteral("git"));
    snippetToolCombo_->addItem(i18n::tr("VS Code (tasks.json)"), QStringLiteral("vscode"));
    snippetToolCombo_->addItem(i18n::tr("SVN (Subversion)"), QStringLiteral("svn"));
    snippetToolCombo_->addItem(i18n::tr("TortoiseGit 外部工具"), QStringLiteral("tortoisegit"));
    copySnippetBtn_ = new QPushButton(i18n::tr("复制配置模板"), snippetCard);
    copySnippetBtn_->setObjectName(QStringLiteral("settingsCopySnippetBtn"));
    copySnippetBtn_->setIcon(apptheme::icon(apptheme::IconId::Clipboard));
    snippetTop->addWidget(new QLabel(i18n::tr("目标工具："), snippetCard));
    snippetTop->addWidget(snippetToolCombo_, 1);
    snippetTop->addWidget(copySnippetBtn_);
    snippetLayout->addLayout(snippetTop);

    snippetPreview_ = new QPlainTextEdit(snippetCard);
    snippetPreview_->setObjectName(QStringLiteral("settingsSnippetPreview"));
    snippetPreview_->setReadOnly(true);
    snippetPreview_->setFont(apptheme::monoFont(9));
    snippetPreview_->setMaximumHeight(140);
    snippetLayout->addWidget(snippetPreview_);
    snippetStatusLabel_ = new QLabel(snippetCard);
    snippetStatusLabel_->setObjectName(QStringLiteral("settingsSnippetStatusLabel"));
    snippetStatusLabel_->setWordWrap(true);
    snippetStatusLabel_->setVisible(false);
    snippetLayout->addWidget(snippetStatusLabel_);
    root->addWidget(snippetCard);

    // Card 3: Portable Config Bundle (.bfcconfig)
    QVBoxLayout* bundleLayout = nullptr;
    QWidget* bundleCard = makeCard(i18n::tr("便携配置包（.bfcconfig 跨机迁移与备份）"), this, &bundleLayout);
    bundleCard->setObjectName(QStringLiteral("settingsBundleCard"));

    QLabel* bundleHint = new QLabel(
        i18n::tr("导出或导入包含外观主题、浅/深差异调色盘、快捷键、文件格式掩码、外部文件转换器与会话默认模板的完整配置包。"),
        bundleCard);
    bundleHint->setWordWrap(true);
    bundleLayout->addWidget(bundleHint);

    QHBoxLayout* bundleBtns = new QHBoxLayout();
    exportBundleBtn_ = new QPushButton(i18n::tr("导出配置包 (.bfcconfig)..."), bundleCard);
    exportBundleBtn_->setObjectName(QStringLiteral("settingsExportBundleBtn"));
    exportBundleBtn_->setIcon(apptheme::icon(apptheme::IconId::Save));
    importBundleBtn_ = new QPushButton(i18n::tr("导入配置包 (.bfcconfig)..."), bundleCard);
    importBundleBtn_->setObjectName(QStringLiteral("settingsImportBundleBtn"));
    importBundleBtn_->setIcon(apptheme::icon(apptheme::IconId::Open));
    bundleBtns->addWidget(exportBundleBtn_);
    bundleBtns->addWidget(importBundleBtn_);
    bundleBtns->addStretch(1);
    bundleLayout->addLayout(bundleBtns);

    bundleStatusLabel_ = new QLabel(bundleCard);
    bundleStatusLabel_->setObjectName(QStringLiteral("settingsBundleStatusLabel"));
    bundleStatusLabel_->setWordWrap(true);
    bundleStatusLabel_->setVisible(false);
    bundleLayout->addWidget(bundleStatusLabel_);
    root->addWidget(bundleCard);

    // Card 4: External File Converters (direct management entry)
    QVBoxLayout* convLayout = nullptr;
    QWidget* convCard = makeCard(i18n::tr("外部文件转换器（自定义格式预处理）"), this, &convLayout);
    convCard->setObjectName(QStringLiteral("settingsConverterCard"));

    auto* convHint = new QLabel(
        i18n::tr("按文件掩码调用本机命令行工具，将二进制文档或专用格式转为纯文本后再比较（只读，绝不修改源文件）。"),
        convCard);
    convHint->setWordWrap(true);
    convLayout->addWidget(convHint);

    auto* convRow = new QHBoxLayout();
    convRow->setSpacing(8);
    converterSummaryLabel_ = new QLabel(convCard);
    converterSummaryLabel_->setObjectName(QStringLiteral("settingsConverterSummaryLabel"));
    converterSummaryLabel_->setProperty("role", QStringLiteral("mutedHint"));
    converterSummaryLabel_->setWordWrap(true);
    manageConvertersBtn_ = new QPushButton(i18n::tr("管理外部文件转换器..."), convCard);
    manageConvertersBtn_->setObjectName(QStringLiteral("settingsManageConvertersBtn"));
    manageConvertersBtn_->setIcon(apptheme::icon(apptheme::IconId::Settings));
    convRow->addWidget(converterSummaryLabel_, 1);
    convRow->addWidget(manageConvertersBtn_, 0, Qt::AlignVCenter);
    convLayout->addLayout(convRow);
    root->addWidget(convCard);

    root->addStretch(1);

    connect(openPortableDirBtn_, &QPushButton::clicked, this, [this]() {
        const QString iniPath = settingsstore::portableConfigPath();
        if (iniPath.isEmpty()) return;
        const QString dirPath = QFileInfo(iniPath).absolutePath();
        if (!dirPath.isEmpty()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(dirPath));
        }
    });
    connect(gitDiffBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::configureGitDiff);
    connect(gitMergeBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::configureGitMerge);
    connect(gitBothBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::configureGitBoth);
    connect(gitRemoveBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::removeGitConfig);
    connect(refreshBtn, &QPushButton::clicked, this, &SettingsIntegrationPage::refreshGitStatus);
    connect(explorerClassicBtn_, &QPushButton::clicked, this, [this]() {
        runExplorerIntegration(QStringLiteral("Install"), QStringLiteral("ClassicCom"));
    });
    connect(explorerWin11Btn_, &QPushButton::clicked, this, [this]() {
        runExplorerIntegration(QStringLiteral("Install"), QStringLiteral("SparseMsix"));
    });
    connect(explorerRemoveBtn_, &QPushButton::clicked, this, [this]() {
        runExplorerIntegration(QStringLiteral("Uninstall"), QStringLiteral("SparseMsix"));
    });
    connect(snippetToolCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsIntegrationPage::updateSnippetPreview);
    connect(copySnippetBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::copySnippet);
    connect(exportBundleBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::exportConfigBundle);
    connect(importBundleBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::importConfigBundle);
    connect(manageConvertersBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::manageExternalConverters);

    gitTaskHost_ = new comparetask::AsyncTaskHost(this);
    explorerTaskHost_ = new comparetask::AsyncTaskHost(this);
    gitStatusLabel_->setText(i18n::tr("Git 状态：点击进入本页后自动检测..."));
    gitDiffBtn_->setEnabled(false);
    gitMergeBtn_->setEnabled(false);
    gitBothBtn_->setEnabled(false);
    gitRemoveBtn_->setEnabled(false);
    refreshPortableStatus();
    refreshConverterSummary();
    updateSnippetPreview();
}

void SettingsIntegrationPage::refreshPortableStatus()
{
    if (!portableStatusLabel_ || !portableDetailLabel_ || !openPortableDirBtn_) {
        return;
    }
    if (settingsstore::isPortableMode()) {
        QString roReason;
        const bool readOnly = settingsstore::isPortableConfigReadOnly(&roReason);
        const QString iniPath = QDir::toNativeSeparators(settingsstore::portableConfigPath());
        const QString dataDir = QDir::toNativeSeparators(settingsstore::portableDataDir());
        portableStatusLabel_->setText(
            readOnly
                ? i18n::tr("当前运行模式：绿色便携模式（配置目录只读，修改暂无法落盘）")
                : i18n::tr("当前运行模式：绿色便携模式（零写 Windows 注册表）"));
        QString detail = i18n::tr("配置文件：%1\n本地数据目录：%2").arg(iniPath, dataDir);
        if (readOnly && !roReason.isEmpty()) {
            detail += QStringLiteral("\n") + roReason;
        }
        portableDetailLabel_->setText(detail);
        openPortableDirBtn_->setVisible(true);
        openPortableDirBtn_->setEnabled(!iniPath.isEmpty());
    } else {
        portableStatusLabel_->setText(
            i18n::tr("当前运行模式：标准安装模式（配置存储于当前用户 Windows 注册表）"));
        portableDetailLabel_->setText(
            i18n::tr("提示：在程序目录放置空白文件 portable.flag 或 Compare.ini，即可启用真零写注册表的绿色便携模式。"));
        openPortableDirBtn_->setVisible(false);
    }
}

void SettingsIntegrationPage::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refreshPortableStatus();
    refreshConverterSummary();
    if (!gitInspectedOnce_) {
        gitInspectedOnce_ = true;
        refreshGitStatus();
    }
}

void SettingsIntegrationPage::refreshConverterSummary()
{
    if (!converterSummaryLabel_) return;
    const QVector<externalconverter::Rule> rules = externalconverter::rules();
    int enabledCount = 0;
    for (const auto& r : rules) {
        if (r.enabled) ++enabledCount;
    }
    if (rules.isEmpty()) {
        converterSummaryLabel_->setText(i18n::tr("当前尚未配置外部文件转换器规则。"));
    } else {
        converterSummaryLabel_->setText(
            i18n::tr("已配置 %1 条规则（其中 %2 条已启用，%3 条已禁用）。")
                .arg(rules.size())
                .arg(enabledCount)
                .arg(rules.size() - enabledCount));
    }
}

void SettingsIntegrationPage::manageExternalConverters()
{
    ExternalConverterDialog dlg(this);
    dlg.exec();
    refreshConverterSummary();
}

QString SettingsIntegrationPage::currentExePath() const
{
    const QString appPath = QCoreApplication::applicationFilePath();
    return appPath.isEmpty() ? QStringLiteral("Compare.exe") : appPath;
}

QString SettingsIntegrationPage::resolveExplorerScriptPath() const
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("tools/manage_explorer_integration.ps1")),
        QDir(appDir).filePath(QStringLiteral("../tools/manage_explorer_integration.ps1")),
        QDir(appDir).filePath(QStringLiteral("../../Source/tools/manage_explorer_integration.ps1"))
    };
    for (const QString& c : candidates) {
        if (QFileInfo::exists(c)) return QFileInfo(c).canonicalFilePath();
    }
    return QString();
}

void SettingsIntegrationPage::runExplorerIntegration(const QString& action, const QString& mode)
{
    if (!explorerTaskHost_ || explorerTaskHost_->isRunning()) return;
    const QString scriptPath = resolveExplorerScriptPath();
    if (scriptPath.isEmpty()) {
        explorerStatusLabel_->setText(i18n::tr("未找到 tools/manage_explorer_integration.ps1，请从完整安装目录运行。"));
        explorerStatusLabel_->setVisible(true);
        return;
    }
    const QString exePath = currentExePath();
    const QString uiLang = i18n::activeLanguage();
    explorerClassicBtn_->setEnabled(false);
    explorerWin11Btn_->setEnabled(false);
    explorerRemoveBtn_->setEnabled(false);
    explorerStatusLabel_->setText(i18n::tr("正在执行资源管理器右键菜单配置，请稍候..."));
    explorerStatusLabel_->setVisible(true);

    auto outMsg = std::make_shared<QString>();
    QPointer<SettingsIntegrationPage> self(this);
    explorerTaskHost_->start(
        [scriptPath, exePath, uiLang, action, mode, outMsg](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            QProcess proc;
            const QString pwshExe = QStandardPaths::findExecutable(QStringLiteral("pwsh"));
            if (!pwshExe.isEmpty()) {
                proc.setProgram(pwshExe);
                QStringList args = {
                    QStringLiteral("-NoProfile"),
                    QStringLiteral("-File"), scriptPath,
                    QStringLiteral("-Action"), action,
                    QStringLiteral("-Mode"), mode,
                    QStringLiteral("-Language"), uiLang
                };
                if (action != QLatin1String("Uninstall")) {
                    args << QStringLiteral("-ExecutablePath") << exePath;
                }
                proc.setArguments(args);
            } else {
                const QString winPs = QStandardPaths::findExecutable(QStringLiteral("powershell.exe"));
                proc.setProgram(winPs.isEmpty() ? QStringLiteral("powershell.exe") : winPs);
                QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
                env.insert(QStringLiteral("BFC_EXT_SCRIPT"), scriptPath);
                env.insert(QStringLiteral("BFC_EXT_ACTION"), action);
                env.insert(QStringLiteral("BFC_EXT_MODE"), mode);
                env.insert(QStringLiteral("BFC_EXT_EXE"), exePath);
                env.insert(QStringLiteral("BFC_EXT_LANG"), uiLang);
                proc.setProcessEnvironment(env);
                const QString runner = QStringLiteral(
                    "[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false); "
                    "$OutputEncoding = [System.Text.UTF8Encoding]::new($false); "
                    "$code = (Get-Content -LiteralPath $env:BFC_EXT_SCRIPT -Raw -Encoding UTF8) "
                    "-replace '(?m)^\\s*#Requires\\s+-Version\\s+7\\.0\\s*$', ''; "
                    "$p = @{ Action = $env:BFC_EXT_ACTION; Mode = $env:BFC_EXT_MODE; Language = $env:BFC_EXT_LANG }; "
                    "if ($env:BFC_EXT_ACTION -ne 'Uninstall') { $p.ExecutablePath = $env:BFC_EXT_EXE }; "
                    "& ([scriptblock]::Create($code)) @p");
                proc.setArguments({QStringLiteral("-NoProfile"),
                                   QStringLiteral("-InputFormat"), QStringLiteral("None"),
                                   QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                                   QStringLiteral("-Command"), runner});
            }
            proc.start();
            comparetask::AsyncTaskOutcome res;
            if (!proc.waitForStarted(5000)) {
                *outMsg = i18n::tr("未检测到 PowerShell 运行环境，请通过安装程序启用右键菜单。");
                res.ok = false;
                return res;
            }
            proc.closeWriteChannel();
            bool finished = false;
            for (int tick = 0; tick < 150; ++tick) {
                if (canceled.load(std::memory_order_acquire)) {
                    proc.kill();
                    proc.waitForFinished(1000);
                    res.canceled = true;
                    return res;
                }
                if (proc.waitForFinished(100)) {
                    finished = true;
                    break;
                }
            }
            if (!finished) {
                proc.kill();
                proc.waitForFinished(1000);
                *outMsg = i18n::tr("右键菜单配置超时（15 秒）。");
                res.ok = false;
                return res;
            }
            const auto decodeProcessText = [](const QByteArray& raw) -> QString {
                if (raw.isEmpty()) return QString();
                const QString utf8 = QString::fromUtf8(raw);
                if (!utf8.contains(QChar(0xFFFD))) {
                    return utf8.trimmed();
                }
                return QString::fromLocal8Bit(raw).trimmed();
            };
            const QString stdOut = decodeProcessText(proc.readAllStandardOutput());
            const QString stdErr = decodeProcessText(proc.readAllStandardError());
            res.ok = (proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0);
            *outMsg = res.ok
                ? (!stdOut.isEmpty() ? stdOut : i18n::tr("资源管理器右键菜单配置已完成。"))
                : (!stdErr.isEmpty() ? stdErr : (!stdOut.isEmpty() ? stdOut : i18n::tr("右键菜单配置失败。")));
            return res;
        },
        [self, outMsg](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            self->explorerClassicBtn_->setEnabled(true);
            self->explorerWin11Btn_->setEnabled(true);
            self->explorerRemoveBtn_->setEnabled(true);
            if (out.canceled) return;
            self->explorerStatusLabel_->setText(*outMsg);
            self->explorerStatusLabel_->setVisible(true);
        });
}

void SettingsIntegrationPage::refreshGitStatus()
{
    if (!gitTaskHost_ || gitTaskHost_->isRunning()) {
        return;
    }
    gitStatusLabel_->setText(i18n::tr("Git 状态：正在检测本机 Git 配置..."));
    gitDiffBtn_->setEnabled(false);
    gitMergeBtn_->setEnabled(false);
    gitBothBtn_->setEnabled(false);
    gitRemoveBtn_->setEnabled(false);
    auto statusPtr = std::make_shared<externaltoolconfig::GitIntegrationStatus>();
    QPointer<SettingsIntegrationPage> self(this);
    gitTaskHost_->start(
        [statusPtr](const std::atomic_bool&,
                    const comparetask::AsyncTaskHost::ProgressReporter&) {
            *statusPtr = externaltoolconfig::inspectGitIntegration();
            comparetask::AsyncTaskOutcome res;
            res.ok = true;
            return res;
        },
        [self, statusPtr](const comparetask::AsyncTaskOutcome&) {
            if (!self) return;
            const externaltoolconfig::GitIntegrationStatus& st = *statusPtr;
            if (!st.gitAvailable) {
                self->gitStatusLabel_->setText(i18n::tr("Git 状态：未检测到 Git（请安装 Git 并确认已加入系统 PATH）"));
                self->gitDetailLabel_->setText(i18n::tr("下方仍可复制手动配置模板。"));
                self->gitDetailLabel_->setVisible(true);
                self->gitDiffBtn_->setEnabled(false);
                self->gitMergeBtn_->setEnabled(false);
                self->gitBothBtn_->setEnabled(false);
                self->gitRemoveBtn_->setEnabled(false);
                return;
            }
            self->gitStatusLabel_->setText(i18n::tr("Git 状态：已检测到 %1").arg(st.gitVersion));
            const QString diffState = st.compareConfiguredAsDiff
                ? i18n::tr("已设为 Compare")
                : (st.currentDiffTool.isEmpty() ? i18n::tr("未配置") : st.currentDiffTool);
            const QString mergeState = st.compareConfiguredAsMerge
                ? i18n::tr("已设为 Compare")
                : (st.currentMergeTool.isEmpty() ? i18n::tr("未配置") : st.currentMergeTool);
            self->gitDetailLabel_->setText(
                i18n::tr("当前全局 diff.tool：%1    |    merge.tool：%2").arg(diffState, mergeState));
            self->gitDetailLabel_->setVisible(true);
            self->gitDiffBtn_->setEnabled(true);
            self->gitMergeBtn_->setEnabled(true);
            self->gitBothBtn_->setEnabled(true);
            self->gitRemoveBtn_->setEnabled(st.compareConfiguredAsDiff || st.compareConfiguredAsMerge
                                      || !st.currentDiffCmd.isEmpty() || !st.currentMergeCmd.isEmpty());
        });
}

void SettingsIntegrationPage::configureGitDiff()
{
    if (!gitTaskHost_ || gitTaskHost_->isRunning()) return;
    gitDiffBtn_->setEnabled(false); gitMergeBtn_->setEnabled(false);
    gitBothBtn_->setEnabled(false); gitRemoveBtn_->setEnabled(false);
    gitStatusLabel_->setText(i18n::tr("正在配置 Git 全局 difftool..."));
    const QString exe = currentExePath();
    auto errBox = std::make_shared<QString>();
    QPointer<SettingsIntegrationPage> self(this);
    gitTaskHost_->start(
        [exe, errBox](const std::atomic_bool&, const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            out.ok = externaltoolconfig::configureGitDiffTool(exe, true, errBox.get());
            out.error = *errBox;
            return out;
        },
        [self](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            self->refreshGitStatus();
            if (!out.ok) {
                self->gitDetailLabel_->setText(i18n::tr("Git 配置失败：") + out.error);
                self->gitDetailLabel_->setVisible(true);
            } else {
                ToastWidget::showToast(self->window(), i18n::tr("已将 Compare 设为 Git 全局 difftool"));
            }
        });
}

void SettingsIntegrationPage::configureGitMerge()
{
    if (!gitTaskHost_ || gitTaskHost_->isRunning()) return;
    gitDiffBtn_->setEnabled(false); gitMergeBtn_->setEnabled(false);
    gitBothBtn_->setEnabled(false); gitRemoveBtn_->setEnabled(false);
    gitStatusLabel_->setText(i18n::tr("正在配置 Git 全局 mergetool..."));
    const QString exe = currentExePath();
    auto errBox = std::make_shared<QString>();
    QPointer<SettingsIntegrationPage> self(this);
    gitTaskHost_->start(
        [exe, errBox](const std::atomic_bool&, const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            out.ok = externaltoolconfig::configureGitMergeTool(exe, true, errBox.get());
            out.error = *errBox;
            return out;
        },
        [self](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            self->refreshGitStatus();
            if (!out.ok) {
                self->gitDetailLabel_->setText(i18n::tr("Git 配置失败：") + out.error);
                self->gitDetailLabel_->setVisible(true);
            } else {
                ToastWidget::showToast(self->window(), i18n::tr("已将 Compare 设为 Git 全局 mergetool"));
            }
        });
}

void SettingsIntegrationPage::configureGitBoth()
{
    if (!gitTaskHost_ || gitTaskHost_->isRunning()) return;
    gitDiffBtn_->setEnabled(false); gitMergeBtn_->setEnabled(false);
    gitBothBtn_->setEnabled(false); gitRemoveBtn_->setEnabled(false);
    gitStatusLabel_->setText(i18n::tr("正在配置 Git 全局 difftool 与 mergetool..."));
    const QString exe = currentExePath();
    auto errBox = std::make_shared<QString>();
    QPointer<SettingsIntegrationPage> self(this);
    gitTaskHost_->start(
        [exe, errBox](const std::atomic_bool&, const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            out.ok = externaltoolconfig::configureGitDiffTool(exe, true, errBox.get())
                && externaltoolconfig::configureGitMergeTool(exe, true, errBox.get());
            out.error = *errBox;
            return out;
        },
        [self](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            self->refreshGitStatus();
            if (!out.ok) {
                self->gitDetailLabel_->setText(i18n::tr("Git 配置失败：") + out.error);
                self->gitDetailLabel_->setVisible(true);
            } else {
                ToastWidget::showToast(self->window(), i18n::tr("已将 Compare 设为 Git 全局 difftool 与 mergetool"));
            }
        });
}

void SettingsIntegrationPage::removeGitConfig()
{
    if (!gitTaskHost_ || gitTaskHost_->isRunning()) return;
    gitDiffBtn_->setEnabled(false); gitMergeBtn_->setEnabled(false);
    gitBothBtn_->setEnabled(false); gitRemoveBtn_->setEnabled(false);
    gitStatusLabel_->setText(i18n::tr("正在移除 Git 全局配置..."));
    auto errBox = std::make_shared<QString>();
    QPointer<SettingsIntegrationPage> self(this);
    gitTaskHost_->start(
        [errBox](const std::atomic_bool&, const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome out;
            out.ok = externaltoolconfig::removeGitIntegration(errBox.get());
            out.error = *errBox;
            return out;
        },
        [self](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            self->refreshGitStatus();
            if (!out.ok) {
                self->gitDetailLabel_->setText(i18n::tr("移除 Git 配置失败：") + out.error);
                self->gitDetailLabel_->setVisible(true);
            } else {
                ToastWidget::showToast(self->window(), i18n::tr("已从 Git 全局配置中移除 Compare 相关项"));
            }
        });
}

void SettingsIntegrationPage::updateSnippetPreview()
{
    const QString key = snippetToolCombo_->currentData().toString();
    const QString exe = currentExePath();
    if (key == QLatin1String("vscode")) {
        snippetPreview_->setPlainText(externaltoolconfig::vsCodeSettingsSnippet(exe));
    } else if (key == QLatin1String("svn")) {
        snippetPreview_->setPlainText(externaltoolconfig::svnConfigSnippet(exe));
    } else if (key == QLatin1String("tortoisegit")) {
        snippetPreview_->setPlainText(externaltoolconfig::tortoiseGitSnippet(exe));
    } else {
        snippetPreview_->setPlainText(externaltoolconfig::gitConfigSnippet(exe));
    }
}

void SettingsIntegrationPage::copySnippet()
{
    if (QClipboard* cb = QApplication::clipboard()) {
        cb->setText(snippetPreview_->toPlainText());
    }
    snippetStatusLabel_->setText(i18n::tr("已将当前工具的配置模板复制到剪贴板。"));
    snippetStatusLabel_->setVisible(true);
}

void SettingsIntegrationPage::exportConfigBundle()
{
    QString path = QFileDialog::getSaveFileName(
        this, i18n::tr("导出便携配置包"), QStringLiteral("CompareConfig.bfcconfig"),
        i18n::tr("Compare 配置包 (*.bfcconfig)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QStringLiteral(".bfcconfig");
    }
    QString err;
    if (!configbundle::saveBundleFile(path, &err)) {
        QMessageBox::warning(this, i18n::tr("导出配置包失败"), err);
        return;
    }
    bundleStatusLabel_->setText(i18n::tr("已导出配置包：") + path);
    bundleStatusLabel_->setVisible(true);
}

void SettingsIntegrationPage::importConfigBundle()
{
    const QString path = QFileDialog::getOpenFileName(
        this, i18n::tr("导入便携配置包"), QString(),
        i18n::tr("Compare 配置包 (*.bfcconfig);;JSON 文件 (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    configbundle::ImportSummary summary;
    QString err;
    if (!configbundle::loadBundleFile(path, &summary, &err)) {
        QMessageBox::warning(this, i18n::tr("导入配置包失败"), err);
        return;
    }
    QString statusText =
        i18n::tr("导入成功：调色盘 %1 项、快捷键 %2 项、格式规则 %3 项、外部转换器 %4 项、会话模板 %5 项。")
            .arg(summary.appliedPaletteColors)
            .arg(summary.appliedShortcuts)
            .arg(summary.appliedFormats)
            .arg(summary.appliedConverters)
            .arg(summary.appliedSessionDefaults);
    if (summary.appliedConverters > 0) {
        statusText += i18n::tr("（导入的外部转换器已默认全部禁用，请逐条审核后启用）");
    }
    bundleStatusLabel_->setText(statusText);
    bundleStatusLabel_->setVisible(true);
    refreshConverterSummary();
    emit bundleImported();
    if (summary.appliedConverters > 0) {
        QMessageBox box(this);
        box.setIcon(QMessageBox::Warning);
        box.setWindowTitle(i18n::tr("安全提示：已隔离导入的外部转换器"));
        box.setText(
            i18n::tr("此配置包包含 %1 条外部文件转换器规则。\n\n"
                 "外部转换器会在比较对应文件时执行本机命令行程序。为防止陌生配置包带来安全风险，"
                 "所有导入的规则已默认设为“禁用”。\n\n"
                 "您可以立即审核并启用，或稍后在本页「外部文件转换器」中点击「管理外部文件转换器...」逐条核对。")
                .arg(summary.appliedConverters));
        QPushButton* reviewBtn = box.addButton(i18n::tr("立即审核转换器..."), QMessageBox::AcceptRole);
        box.addButton(i18n::tr("稍后处理"), QMessageBox::RejectRole);
        box.exec();
        if (box.clickedButton() == reviewBtn) {
            manageExternalConverters();
        }
    }
}
