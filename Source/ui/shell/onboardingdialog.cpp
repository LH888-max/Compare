#include "onboardingdialog.h"

#include "apptheme.h"
#include "asynctaskhost.h"
#include "externaltoolconfig.h"
#include "i18n.h"
#include "preferencesbus.h"
#include "segmentedgroup.h"
#include "settingsstore.h"
#include "toggleswitch.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QToolButton>
#include <QVBoxLayout>

#include <memory>

namespace {

QString resolveExplorerScript()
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

} // namespace

OnboardingDialog::OnboardingDialog(QWidget* parent)
    : QDialog(parent),
      taskHost_(new comparetask::AsyncTaskHost(this)),
      initialLanguage_(i18n::normalizeLanguageCode(settingsstore::readLanguage()))
{
    setObjectName(QStringLiteral("onboardingDialog"));
    setProperty("bfcThemeAware", true);
    setWindowTitle(i18n::tr("首次上手向导"));
    setMinimumWidth(520);
    resize(548, 430);
    connect(this, &QDialog::rejected, this, []() {
        settingsstore::writeOnboardingCompleted(true);
    });

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24, 22, 24, 18);
    root->setSpacing(14);

    // Header
    auto* heroRow = new QHBoxLayout();
    heroRow->setContentsMargins(0, 0, 0, 0);
    heroRow->setSpacing(12);
    auto* iconLbl = new QLabel(this);
    iconLbl->setFixedSize(40, 40);
    iconLbl->setScaledContents(true);
    const QIcon appIcon = (qApp && !qApp->windowIcon().isNull())
        ? qApp->windowIcon()
        : QIcon(QStringLiteral(":/app/app_icon.ico"));
    iconLbl->setPixmap(appIcon.pixmap(QSize(40, 40)));
    heroRow->addWidget(iconLbl, 0, Qt::AlignTop);

    auto* titleCol = new QVBoxLayout();
    titleCol->setContentsMargins(0, 0, 0, 0);
    titleCol->setSpacing(3);
    auto* titleLbl = new QLabel(i18n::tr("欢迎使用 Compare 对比大师"), this);
    titleLbl->setProperty("role", QStringLiteral("strongTitle"));
    QFont tf = titleLbl->font();
    if (tf.pointSizeF() > 0.0) tf.setPointSizeF(tf.pointSizeF() + 2.5);
    titleLbl->setFont(tf);
    auto* subLbl = new QLabel(
        i18n::tr("纯本地文件、文件夹、表格、图像与二进制比较工具。花几秒按习惯选好外观与快捷入口即可开始："),
        this);
    subLbl->setProperty("role", QStringLiteral("mutedHint"));
    subLbl->setWordWrap(true);
    titleCol->addWidget(titleLbl);
    titleCol->addWidget(subLbl);
    heroRow->addLayout(titleCol, 1);
    root->addLayout(heroRow);

    // Card 1: Appearance & Language
    auto* lookHeader = new QLabel(i18n::tr("外观与语言"), this);
    lookHeader->setProperty("role", QStringLiteral("groupHeader"));
    root->addWidget(lookHeader);

    auto* lookCard = new QFrame(this);
    lookCard->setProperty("unifiedGroup", true);
    lookCard->setFrameShape(QFrame::NoFrame);
    auto* lookForm = new QFormLayout(lookCard);
    lookForm->setContentsMargins(14, 12, 14, 12);
    lookForm->setSpacing(10);

    themeGroup_ = new SegmentedGroup(lookCard);
    themeGroup_->setObjectName(QStringLiteral("onboardingThemeGroup"));
    auto* themeBtns = new QButtonGroup(this);
    themeBtns->setExclusive(true);
    auto makeSeg = [this](const QString& obj, const QString& txt) {
        auto* b = new QToolButton(themeGroup_);
        b->setObjectName(obj);
        b->setText(txt);
        b->setCheckable(true);
        return b;
    };
    systemBtn_ = makeSeg(QStringLiteral("onboardingThemeSystem"), i18n::tr("跟随系统"));
    lightBtn_ = makeSeg(QStringLiteral("onboardingThemeLight"), i18n::tr("浅色"));
    darkBtn_ = makeSeg(QStringLiteral("onboardingThemeDark"), i18n::tr("深色"));
    themeBtns->addButton(systemBtn_, 0);
    themeBtns->addButton(lightBtn_, 1);
    themeBtns->addButton(darkBtn_, 2);
    themeGroup_->setButtons({systemBtn_, lightBtn_, darkBtn_});
    const auto curMode = apptheme::currentMode();
    systemBtn_->setChecked(curMode == apptheme::Mode::System);
    lightBtn_->setChecked(curMode == apptheme::Mode::Light);
    darkBtn_->setChecked(curMode == apptheme::Mode::Dark);
    themeGroup_->refreshSelection(false);
    connect(systemBtn_, &QToolButton::clicked, this, [this]() { applySelectedTheme(QStringLiteral("system")); });
    connect(lightBtn_, &QToolButton::clicked, this, [this]() { applySelectedTheme(QStringLiteral("light")); });
    connect(darkBtn_, &QToolButton::clicked, this, [this]() { applySelectedTheme(QStringLiteral("dark")); });
    lookForm->addRow(i18n::tr("界面外观"), themeGroup_);

    languageCombo_ = new QComboBox(lookCard);
    languageCombo_->setObjectName(QStringLiteral("onboardingLanguageCombo"));
    languageCombo_->addItem(i18n::tr("跟随系统语言（推荐）"), QString::fromLatin1(i18n::kAutoLanguage));
    languageCombo_->addItem(QStringLiteral("简体中文"), QString::fromLatin1(i18n::kChineseLanguage));
    languageCombo_->addItem(QStringLiteral("English"), QString::fromLatin1(i18n::kEnglishLanguage));
    const int langIdx = languageCombo_->findData(initialLanguage_);
    languageCombo_->setCurrentIndex(langIdx >= 0 ? langIdx : 0);
    lookForm->addRow(i18n::tr("界面语言"), languageCombo_);
    root->addWidget(lookCard);

    // Card 2: Optional integrations
    auto* intHeader = new QLabel(i18n::tr("可选系统快捷入口（随时可在「设置 → 工具集成与配置」调整）"), this);
    intHeader->setProperty("role", QStringLiteral("groupHeader"));
    root->addWidget(intHeader);

    auto* intCard = new QFrame(this);
    intCard->setProperty("unifiedGroup", true);
    intCard->setFrameShape(QFrame::NoFrame);
    auto* intLay = new QVBoxLayout(intCard);
    intLay->setContentsMargins(14, 12, 14, 12);
    intLay->setSpacing(10);

    explorerCheck_ = new ToggleSwitch(i18n::tr("添加到资源管理器右键菜单（快速选择左侧并对比）"), intCard);
    explorerCheck_->setObjectName(QStringLiteral("onboardingExplorerToggle"));
    explorerCheck_->setChecked(false);
    intLay->addWidget(explorerCheck_);

    auto* div = new QFrame(intCard);
    div->setProperty("unifiedDivider", true);
    intLay->addWidget(div);

    gitCheck_ = new ToggleSwitch(i18n::tr("设为 Git 默认差异与合并工具（git difftool / mergetool）"), intCard);
    gitCheck_->setObjectName(QStringLiteral("onboardingGitToggle"));
    gitCheck_->setChecked(false);
    intLay->addWidget(gitCheck_);

    auto* intHint = new QLabel(
        i18n::tr("不勾选不会修改任何系统注册表或 Git 配置；全程纯本地离线运行。"), intCard);
    intHint->setProperty("role", QStringLiteral("mutedHint"));
    intHint->setWordWrap(true);
    intLay->addWidget(intHint);
    root->addWidget(intCard);

    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName(QStringLiteral("onboardingStatusLabel"));
    statusLabel_->setProperty("role", QStringLiteral("mutedHint"));
    statusLabel_->setWordWrap(true);
    statusLabel_->setVisible(false);
    root->addWidget(statusLabel_);

    root->addStretch(1);

    // Footer buttons
    auto* btnRow = new QHBoxLayout();
    btnRow->setContentsMargins(0, 4, 0, 0);
    btnRow->setSpacing(10);
    btnRow->addStretch(1);

    skipBtn_ = new QPushButton(i18n::tr("跳过"), this);
    skipBtn_->setObjectName(QStringLiteral("onboardingSkipButton"));
    connect(skipBtn_, &QPushButton::clicked, this, [this]() {
        settingsstore::writeOnboardingCompleted(true);
        reject();
    });
    btnRow->addWidget(skipBtn_);

    startBtn_ = new QPushButton(i18n::tr("开始使用"), this);
    startBtn_->setObjectName(QStringLiteral("onboardingStartButton"));
    startBtn_->setProperty("primaryAction", true);
    startBtn_->setDefault(true);
    connect(startBtn_, &QPushButton::clicked, this, &OnboardingDialog::onFinishClicked);
    btnRow->addWidget(startBtn_);
    root->addLayout(btnRow);
}

OnboardingDialog::~OnboardingDialog()
{
    if (taskHost_) {
        taskHost_->cancelAndWait();
    }
}

void OnboardingDialog::applySelectedTheme(const QString& modeKey)
{
    apptheme::setMode(apptheme::parseMode(modeKey));
    PreferencesBus::instance().notifyThemeChanged();
    apptheme::applyWindowFrame(this, apptheme::isDark());
}

void OnboardingDialog::onFinishClicked()
{
    const QString chosenLang = languageCombo_
        ? languageCombo_->currentData().toString()
        : QString::fromLatin1(i18n::kAutoLanguage);
    settingsstore::writeLanguage(chosenLang);
    const QString effectiveLang = i18n::resolveEffectiveLanguage(chosenLang);
    languageChanged_ = (effectiveLang != i18n::activeLanguage());
    settingsstore::writeOnboardingCompleted(true);

    const bool doExplorer = explorerCheck_ && explorerCheck_->isChecked();
    const bool doGit = gitCheck_ && gitCheck_->isChecked();
    if (!doExplorer && !doGit) {
        accept();
        return;
    }
    runOptionalIntegrations(doExplorer, doGit, effectiveLang);
}

void OnboardingDialog::runOptionalIntegrations(bool installExplorer, bool installGit, const QString& targetLang)
{
    if (!taskHost_ || taskHost_->isRunning()) return;
    startBtn_->setEnabled(false);
    skipBtn_->setEnabled(false);
    statusLabel_->setText(i18n::tr("正在应用所选系统集成，请稍候..."));
    statusLabel_->setVisible(true);

    const QString exePath = QCoreApplication::applicationFilePath();
    const QString scriptPath = resolveExplorerScript();
    const QString uiLang = targetLang.isEmpty() ? i18n::activeLanguage() : targetLang;
    auto notes = std::make_shared<QStringList>();
    QPointer<OnboardingDialog> self(this);

    taskHost_->start(
        [installExplorer, installGit, exePath, scriptPath, uiLang, notes](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter&) {
            comparetask::AsyncTaskOutcome res;
            if (installExplorer && !canceled.load(std::memory_order_acquire)) {
                if (scriptPath.isEmpty()) {
                    notes->append(i18n::tr("未找到右键菜单配置脚本，稍后可在设置中重试。"));
                } else {
                    QString shellExe = QStandardPaths::findExecutable(QStringLiteral("pwsh"));
                    if (shellExe.isEmpty()) {
                        shellExe = QStandardPaths::findExecutable(QStringLiteral("powershell"));
                    }
                    if (!shellExe.isEmpty()) {
                        QProcess proc;
                        proc.start(shellExe, {
                            QStringLiteral("-NoProfile"),
                            QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                            QStringLiteral("-File"), scriptPath,
                            QStringLiteral("-Action"), QStringLiteral("Install"),
                            QStringLiteral("-Mode"), QStringLiteral("ClassicCom"),
                            QStringLiteral("-Language"), uiLang,
                            QStringLiteral("-ExecutablePath"), exePath
                        });
                        if (!proc.waitForFinished(12000) || proc.exitCode() != 0) {
                            notes->append(i18n::tr("右键菜单配置未完全完成，稍后可在「设置 → 工具集成与配置」重试。"));
                        }
                    } else {
                        notes->append(i18n::tr("未检测到 PowerShell，稍后可在「设置 → 工具集成与配置」中启用右键菜单。"));
                    }
                }
            }
            if (installGit && !canceled.load(std::memory_order_acquire)) {
                QString err1, err2;
                const bool ok1 = externaltoolconfig::configureGitDiffTool(exePath, true, &err1);
                const bool ok2 = externaltoolconfig::configureGitMergeTool(exePath, true, &err2);
                if (!ok1 || !ok2) {
                    notes->append(i18n::tr("Git 工具配置失败：%1").arg(!err1.isEmpty() ? err1 : err2));
                }
            }
            res.ok = notes->isEmpty();
            return res;
        },
        [self, notes](const comparetask::AsyncTaskOutcome& out) {
            if (!self) return;
            if (out.ok) {
                self->accept();
                return;
            }
            self->statusLabel_->setText(notes->join(QStringLiteral("\n")));
            self->statusLabel_->setVisible(true);
            self->startBtn_->setEnabled(true);
            self->skipBtn_->setEnabled(true);
            self->startBtn_->setText(i18n::tr("继续进入"));
            disconnect(self->startBtn_, &QPushButton::clicked, self, &OnboardingDialog::onFinishClicked);
            connect(self->startBtn_, &QPushButton::clicked, self, &QDialog::accept);
        });
}
