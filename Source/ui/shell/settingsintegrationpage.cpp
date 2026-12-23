#include "settingsintegrationpage.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "configbundle.h"
#include "externaltoolconfig.h"

#include <QApplication>
#include <QShowEvent>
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

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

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

    // Card 1: Git One-Click Integration
    QVBoxLayout* gitLayout = nullptr;
    QWidget* gitCard = makeCard(text("Git 一键集成（difftool / mergetool）"), this, &gitLayout);
    gitCard->setObjectName(QStringLiteral("settingsGitCard"));

    gitStatusLabel_ = new QLabel(gitCard);
    gitStatusLabel_->setObjectName(QStringLiteral("settingsGitStatusLabel"));
    gitStatusLabel_->setWordWrap(true);
    gitLayout->addWidget(gitStatusLabel_);

    gitDetailLabel_ = new QLabel(gitCard);
    gitDetailLabel_->setObjectName(QStringLiteral("settingsGitDetailLabel"));
    gitDetailLabel_->setWordWrap(true);
    gitLayout->addWidget(gitDetailLabel_);

    QHBoxLayout* gitBtns = new QHBoxLayout();
    gitDiffBtn_ = new QPushButton(text("设为 Git difftool"), gitCard);
    gitDiffBtn_->setObjectName(QStringLiteral("settingsGitDiffBtn"));
    gitMergeBtn_ = new QPushButton(text("设为 Git mergetool"), gitCard);
    gitMergeBtn_->setObjectName(QStringLiteral("settingsGitMergeBtn"));
    gitBothBtn_ = new QPushButton(text("一键全部配置"), gitCard);
    gitBothBtn_->setObjectName(QStringLiteral("settingsGitBothBtn"));
    gitBothBtn_->setProperty("primaryAction", true);
    gitRemoveBtn_ = new QPushButton(text("移除 Compare 配置"), gitCard);
    gitRemoveBtn_->setObjectName(QStringLiteral("settingsGitRemoveBtn"));
    gitRemoveBtn_->setProperty("dangerAction", true);
    QPushButton* refreshBtn = new QPushButton(text("刷新检测"), gitCard);
    refreshBtn->setObjectName(QStringLiteral("settingsGitRefreshBtn"));

    gitBtns->addWidget(gitDiffBtn_);
    gitBtns->addWidget(gitMergeBtn_);
    gitBtns->addWidget(gitBothBtn_);
    gitBtns->addWidget(gitRemoveBtn_);
    gitBtns->addStretch(1);
    gitBtns->addWidget(refreshBtn);
    gitLayout->addLayout(gitBtns);
    root->addWidget(gitCard);

    // Card 2: Developer Tool CLI Snippets
    QVBoxLayout* snippetLayout = nullptr;
    QWidget* snippetCard = makeCard(text("开发者工具集成模板（一键复制）"), this, &snippetLayout);
    snippetCard->setObjectName(QStringLiteral("settingsSnippetCard"));

    QHBoxLayout* snippetTop = new QHBoxLayout();
    snippetToolCombo_ = new QComboBox(snippetCard);
    snippetToolCombo_->setObjectName(QStringLiteral("settingsSnippetCombo"));
    snippetToolCombo_->addItem(text("Git (.gitconfig)"), QStringLiteral("git"));
    snippetToolCombo_->addItem(text("VS Code (tasks.json)"), QStringLiteral("vscode"));
    snippetToolCombo_->addItem(text("SVN (Subversion)"), QStringLiteral("svn"));
    snippetToolCombo_->addItem(text("TortoiseGit 外部工具"), QStringLiteral("tortoisegit"));
    copySnippetBtn_ = new QPushButton(text("复制配置模板"), snippetCard);
    copySnippetBtn_->setObjectName(QStringLiteral("settingsCopySnippetBtn"));
    copySnippetBtn_->setIcon(apptheme::icon(apptheme::IconId::Clipboard));
    snippetTop->addWidget(new QLabel(text("目标工具："), snippetCard));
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
    QWidget* bundleCard = makeCard(text("便携配置包（.bfcconfig 跨机迁移与备份）"), this, &bundleLayout);
    bundleCard->setObjectName(QStringLiteral("settingsBundleCard"));

    QLabel* bundleHint = new QLabel(
        text("导出或导入包含外观主题、浅/深差异调色盘、快捷键、文件格式掩码、外部文件转换器与会话默认模板的完整配置包。"),
        bundleCard);
    bundleHint->setWordWrap(true);
    bundleLayout->addWidget(bundleHint);

    QHBoxLayout* bundleBtns = new QHBoxLayout();
    exportBundleBtn_ = new QPushButton(text("导出配置包 (.bfcconfig)..."), bundleCard);
    exportBundleBtn_->setObjectName(QStringLiteral("settingsExportBundleBtn"));
    exportBundleBtn_->setIcon(apptheme::icon(apptheme::IconId::Save));
    importBundleBtn_ = new QPushButton(text("导入配置包 (.bfcconfig)..."), bundleCard);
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

    root->addStretch(1);

    connect(gitDiffBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::configureGitDiff);
    connect(gitMergeBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::configureGitMerge);
    connect(gitBothBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::configureGitBoth);
    connect(gitRemoveBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::removeGitConfig);
    connect(refreshBtn, &QPushButton::clicked, this, &SettingsIntegrationPage::refreshGitStatus);
    connect(snippetToolCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SettingsIntegrationPage::updateSnippetPreview);
    connect(copySnippetBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::copySnippet);
    connect(exportBundleBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::exportConfigBundle);
    connect(importBundleBtn_, &QPushButton::clicked, this, &SettingsIntegrationPage::importConfigBundle);

    gitTaskHost_ = new comparetask::AsyncTaskHost(this);
    gitStatusLabel_->setText(text("Git 状态：点击进入本页后自动检测..."));
    gitDiffBtn_->setEnabled(false);
    gitMergeBtn_->setEnabled(false);
    gitBothBtn_->setEnabled(false);
    gitRemoveBtn_->setEnabled(false);
    updateSnippetPreview();
}

void SettingsIntegrationPage::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (!gitInspectedOnce_) {
        gitInspectedOnce_ = true;
        refreshGitStatus();
    }
}

QString SettingsIntegrationPage::currentExePath() const
{
    const QString appPath = QCoreApplication::applicationFilePath();
    return appPath.isEmpty() ? QStringLiteral("Compare.exe") : appPath;
}

void SettingsIntegrationPage::refreshGitStatus()
{
    if (!gitTaskHost_ || gitTaskHost_->isRunning()) {
        return;
    }
    gitStatusLabel_->setText(text("Git 状态：正在检测本机 Git 配置..."));
    gitDiffBtn_->setEnabled(false);
    gitMergeBtn_->setEnabled(false);
    gitBothBtn_->setEnabled(false);
    gitRemoveBtn_->setEnabled(false);
    auto statusPtr = std::make_shared<externaltoolconfig::GitIntegrationStatus>();
    gitTaskHost_->start(
        [statusPtr](const std::atomic_bool&,
                    const comparetask::AsyncTaskHost::ProgressReporter&) {
            *statusPtr = externaltoolconfig::inspectGitIntegration();
            comparetask::AsyncTaskOutcome res;
            res.ok = true;
            return res;
        },
        [this, statusPtr](const comparetask::AsyncTaskOutcome&) {
            const externaltoolconfig::GitIntegrationStatus& st = *statusPtr;
            if (!st.gitAvailable) {
                gitStatusLabel_->setText(text("Git 状态：未检测到 Git（请安装 Git 并确认已加入系统 PATH）"));
                gitDetailLabel_->setText(text("下方仍可复制手动配置模板。"));
                gitDiffBtn_->setEnabled(false);
                gitMergeBtn_->setEnabled(false);
                gitBothBtn_->setEnabled(false);
                gitRemoveBtn_->setEnabled(false);
                return;
            }
            gitStatusLabel_->setText(text("Git 状态：已检测到 %1").arg(st.gitVersion));
            const QString diffState = st.compareConfiguredAsDiff
                ? text("已设为 Compare")
                : (st.currentDiffTool.isEmpty() ? text("未配置") : st.currentDiffTool);
            const QString mergeState = st.compareConfiguredAsMerge
                ? text("已设为 Compare")
                : (st.currentMergeTool.isEmpty() ? text("未配置") : st.currentMergeTool);
            gitDetailLabel_->setText(
                text("当前全局 diff.tool：%1    |    merge.tool：%2").arg(diffState, mergeState));
            gitDiffBtn_->setEnabled(true);
            gitMergeBtn_->setEnabled(true);
            gitBothBtn_->setEnabled(true);
            gitRemoveBtn_->setEnabled(st.compareConfiguredAsDiff || st.compareConfiguredAsMerge
                                      || !st.currentDiffCmd.isEmpty() || !st.currentMergeCmd.isEmpty());
        });
}

void SettingsIntegrationPage::configureGitDiff()
{
    QString err;
    if (!externaltoolconfig::configureGitDiffTool(currentExePath(), true, &err)) {
        QMessageBox::warning(this, text("Git 配置失败"), err);
        return;
    }
    refreshGitStatus();
    QMessageBox::information(this, text("Git 配置完成"),
                             text("已将 Compare 设为 Git 全局 difftool，可直接运行 git difftool。"));
}

void SettingsIntegrationPage::configureGitMerge()
{
    QString err;
    if (!externaltoolconfig::configureGitMergeTool(currentExePath(), true, &err)) {
        QMessageBox::warning(this, text("Git 配置失败"), err);
        return;
    }
    refreshGitStatus();
    QMessageBox::information(this, text("Git 配置完成"),
                             text("已将 Compare 设为 Git 全局 mergetool，可直接运行 git mergetool。"));
}

void SettingsIntegrationPage::configureGitBoth()
{
    QString err;
    if (!externaltoolconfig::configureGitDiffTool(currentExePath(), true, &err)
        || !externaltoolconfig::configureGitMergeTool(currentExePath(), true, &err)) {
        QMessageBox::warning(this, text("Git 配置失败"), err);
        return;
    }
    refreshGitStatus();
    QMessageBox::information(this, text("Git 配置完成"),
                             text("已将 Compare 同时设为 Git 全局 difftool 与 mergetool。"));
}

void SettingsIntegrationPage::removeGitConfig()
{
    QString err;
    if (!externaltoolconfig::removeGitIntegration(&err)) {
        QMessageBox::warning(this, text("移除配置失败"), err);
        return;
    }
    refreshGitStatus();
    QMessageBox::information(this, text("已移除配置"),
                             text("已从 Git 全局配置中移除 Compare 相关项。"));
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
    snippetStatusLabel_->setText(text("已将当前工具的配置模板复制到剪贴板。"));
    snippetStatusLabel_->setVisible(true);
}

void SettingsIntegrationPage::exportConfigBundle()
{
    QString path = QFileDialog::getSaveFileName(
        this, text("导出便携配置包"), QStringLiteral("CompareConfig.bfcconfig"),
        text("Compare 配置包 (*.bfcconfig)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QStringLiteral(".bfcconfig");
    }
    QString err;
    if (!configbundle::saveBundleFile(path, &err)) {
        QMessageBox::warning(this, text("导出配置包失败"), err);
        return;
    }
    bundleStatusLabel_->setText(text("已导出配置包：") + path);
    bundleStatusLabel_->setVisible(true);
}

void SettingsIntegrationPage::importConfigBundle()
{
    const QString path = QFileDialog::getOpenFileName(
        this, text("导入便携配置包"), QString(),
        text("Compare 配置包 (*.bfcconfig);;JSON 文件 (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    configbundle::ImportSummary summary;
    QString err;
    if (!configbundle::loadBundleFile(path, &summary, &err)) {
        QMessageBox::warning(this, text("导入配置包失败"), err);
        return;
    }
    bundleStatusLabel_->setText(
        text("导入成功：调色盘 %1 项、快捷键 %2 项、格式规则 %3 项、外部转换器 %4 项、会话模板 %5 项。")
            .arg(summary.appliedPaletteColors)
            .arg(summary.appliedShortcuts)
            .arg(summary.appliedFormats)
            .arg(summary.appliedConverters)
            .arg(summary.appliedSessionDefaults));
    bundleStatusLabel_->setVisible(true);
    emit bundleImported();
}
