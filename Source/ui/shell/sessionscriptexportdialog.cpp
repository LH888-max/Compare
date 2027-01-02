#include "sessionscriptexportdialog.h"

#include "apptheme_tokens.h"
#include "atomicdocumentwriter.h"
#include "i18n.h"
#include "toggleswitch.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

enum ExportMode {
    ModeHtmlReport = 0,
    ModeJsonReport = 1,
    ModeSyncAndReport = 2,
    ModeSyncOnly = 3
};

} // namespace

SessionScriptExportDialog::SessionScriptExportDialog(const QString& workflowId,
                                                     const QString& sessionTitle,
                                                     const QJsonObject& sessionState,
                                                     QWidget* parent)
    : QDialog(parent),
      workflowId_(workflowId),
      sessionTitle_(sessionTitle),
      sessionState_(sessionState)
{
    setObjectName(QStringLiteral("sessionScriptExportDialog"));
    setWindowTitle(i18n::tr("导出自动化脚本 (@script.txt) 向导"));
    resize(740, 560);
    setMinimumSize(600, 440);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* intro = new QLabel(
        i18n::tr("根据当前会话（%1）自动生成带注释的 @script.txt 脚本与 Compare.com 命令行，可用于定时任务与 CI 批处理。")
            .arg(sessionTitle_.isEmpty() ? workflowId_ : sessionTitle_),
        this);
    intro->setWordWrap(true);
    intro->setProperty("role", QStringLiteral("mutedHint"));
    root->addWidget(intro);

    auto* form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(8);

    const bool isFolderLike = (workflowId_ == QLatin1String("folder")
                               || workflowId_ == QLatin1String("foldersync"));

    modeCombo_ = new QComboBox(this);
    modeCombo_->setObjectName(QStringLiteral("scriptExportModeCombo"));
    if (isFolderLike) {
        modeCombo_->addItem(i18n::tr("生成 JSON 差异报告（仅差异项）"), static_cast<int>(ModeJsonReport));
        modeCombo_->addItem(i18n::tr("生成 HTML 差异报告（仅差异项）"), static_cast<int>(ModeHtmlReport));
        modeCombo_->addItem(i18n::tr("生成差异报告并执行同步"), static_cast<int>(ModeSyncAndReport));
        modeCombo_->addItem(i18n::tr("仅执行文件夹同步"), static_cast<int>(ModeSyncOnly));
        if (workflowId_ == QLatin1String("foldersync")) {
            modeCombo_->setCurrentIndex(2);
        }
    } else {
        modeCombo_->addItem(i18n::tr("生成 HTML 差异报告"), static_cast<int>(ModeHtmlReport));
        modeCombo_->addItem(i18n::tr("生成 JSON 结构化报告"), static_cast<int>(ModeJsonReport));
    }
    form->addRow(i18n::tr("脚本任务模式"), modeCombo_);

    reportOutputEdit_ = new QLineEdit(this);
    reportOutputEdit_->setObjectName(QStringLiteral("scriptReportOutputEdit"));
    reportOutputEdit_->setPlaceholderText(i18n::tr("留空使用默认带日期的文件名，例如 report_%date%.html"));
    reportOutputEdit_->setClearButtonEnabled(true);
    form->addRow(i18n::tr("报告输出文件名"), reportOutputEdit_);

    auto* optsRow = new QHBoxLayout();
    optsRow->setContentsMargins(0, 0, 0, 0);
    optsRow->setSpacing(14);
    paramPathsCheck_ = new ToggleSwitch(i18n::tr("使用 %1 / %2 参数化路径（便于复用）"), this);
    paramPathsCheck_->setObjectName(QStringLiteral("scriptParamPathsCheck"));
    dryRunCheck_ = new ToggleSwitch(i18n::tr("命令行附加 --dry-run 预演"), this);
    dryRunCheck_->setObjectName(QStringLiteral("scriptDryRunCheck"));
    optsRow->addWidget(paramPathsCheck_);
    optsRow->addWidget(dryRunCheck_);
    optsRow->addStretch(1);
    form->addRow(i18n::tr("脚本选项"), optsRow);
    root->addLayout(form);

    auto* previewLabel = new QLabel(i18n::tr("@script.txt 脚本预览（可直接微调后复制或保存）"), this);
    previewLabel->setProperty("paneHeader", true);
    root->addWidget(previewLabel);

    scriptEdit_ = new QPlainTextEdit(this);
    scriptEdit_->setObjectName(QStringLiteral("scriptPreviewEdit"));
    scriptEdit_->setFont(apptheme::monoFont(9));
    scriptEdit_->setLineWrapMode(QPlainTextEdit::NoWrap);
    root->addWidget(scriptEdit_, 1);

    auto* cliLabel = new QLabel(i18n::tr("Compare.com 命令行用法"), this);
    cliLabel->setProperty("paneHeader", true);
    root->addWidget(cliLabel);

    auto* cliRow = new QHBoxLayout();
    cliRow->setContentsMargins(0, 0, 0, 0);
    cliRow->setSpacing(6);
    cliEdit_ = new QLineEdit(this);
    cliEdit_->setObjectName(QStringLiteral("scriptCliEdit"));
    cliEdit_->setReadOnly(true);
    cliEdit_->setFont(apptheme::monoFont(9));
    copyCliBtn_ = new QPushButton(i18n::tr("复制命令行"), this);
    copyCliBtn_->setObjectName(QStringLiteral("scriptCopyCliBtn"));
    cliRow->addWidget(cliEdit_, 1);
    cliRow->addWidget(copyCliBtn_);
    root->addLayout(cliRow);

    auto* footer = new QHBoxLayout();
    footer->setContentsMargins(0, 4, 0, 0);
    footer->setSpacing(8);
    feedbackLabel_ = new QLabel(this);
    feedbackLabel_->setObjectName(QStringLiteral("scriptExportFeedbackLabel"));
    feedbackLabel_->setProperty("role", QStringLiteral("mutedHint"));
    footer->addWidget(feedbackLabel_, 1);

    copyScriptBtn_ = new QPushButton(i18n::tr("复制脚本"), this);
    copyScriptBtn_->setObjectName(QStringLiteral("scriptCopyScriptBtn"));
    saveBtn_ = new QPushButton(i18n::tr("保存为 @script.txt..."), this);
    saveBtn_->setObjectName(QStringLiteral("scriptSaveBtn"));
    saveBtn_->setProperty("primaryAction", true);
    saveBtn_->setDefault(true);
    closeBtn_ = new QPushButton(i18n::tr("关闭"), this);
    closeBtn_->setObjectName(QStringLiteral("scriptCloseBtn"));
    footer->addWidget(copyScriptBtn_);
    footer->addWidget(saveBtn_);
    footer->addWidget(closeBtn_);
    root->addLayout(footer);

    connect(modeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &SessionScriptExportDialog::rebuildPreview);
    connect(reportOutputEdit_, &QLineEdit::textChanged,
            this, &SessionScriptExportDialog::rebuildPreview);
    connect(paramPathsCheck_, &QCheckBox::toggled,
            this, &SessionScriptExportDialog::rebuildPreview);
    connect(dryRunCheck_, &QCheckBox::toggled,
            this, &SessionScriptExportDialog::rebuildPreview);
    connect(copyCliBtn_, &QPushButton::clicked,
            this, &SessionScriptExportDialog::copyCliToClipboard);
    connect(copyScriptBtn_, &QPushButton::clicked,
            this, &SessionScriptExportDialog::copyScriptToClipboard);
    connect(saveBtn_, &QPushButton::clicked,
            this, &SessionScriptExportDialog::saveScriptToFile);
    connect(closeBtn_, &QPushButton::clicked, this, &QDialog::accept);

    rebuildPreview();
}

scriptengine::ScriptExportOptions SessionScriptExportDialog::currentOptions() const
{
    scriptengine::ScriptExportOptions opts;
    const int mode = modeCombo_ ? modeCombo_->currentData().toInt() : ModeHtmlReport;
    opts.parameterizePaths = paramPathsCheck_ && paramPathsCheck_->isChecked();
    opts.dryRunCommand = dryRunCheck_ && dryRunCheck_->isChecked();
    opts.reportOutputPath = reportOutputEdit_ ? reportOutputEdit_->text().trimmed() : QString();
    opts.includeReport = (mode != ModeSyncOnly);
    opts.includeSyncCommand = (mode == ModeSyncAndReport || mode == ModeSyncOnly);
    opts.reportLayout = (mode == ModeJsonReport || mode == ModeSyncAndReport)
        ? QStringLiteral("json")
        : QStringLiteral("html");
    return opts;
}

void SessionScriptExportDialog::rebuildPreview()
{
    const scriptengine::ScriptExportOptions opts = currentOptions();
    if (reportOutputEdit_) {
        reportOutputEdit_->setEnabled(opts.includeReport);
    }
    const QString scriptText = scriptengine::generateSessionScript(workflowId_, sessionState_, opts);
    if (scriptEdit_) {
        scriptEdit_->setPlainText(scriptText);
    }
    const auto safeBaseName = [](const QString& raw, const QString& fallback) {
        QString s = raw.trimmed();
        for (QChar& ch : s) {
            const ushort u = ch.unicode();
            if (u < 0x20 || ch == QLatin1Char('\\') || ch == QLatin1Char('/') || ch == QLatin1Char(':')
                || ch == QLatin1Char('*') || ch == QLatin1Char('?') || ch == QLatin1Char('"')
                || ch == QLatin1Char('<') || ch == QLatin1Char('>') || ch == QLatin1Char('|')) {
                ch = QLatin1Char('_');
            }
        }
        while (s.endsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char(' '))) s.chop(1);
        return s.isEmpty() ? fallback : (s + QStringLiteral("_script.txt"));
    };
    const QString defaultFile = savedPath_.isEmpty()
        ? safeBaseName(sessionTitle_, QStringLiteral("script.txt"))
        : savedPath_;
    if (cliEdit_) {
        cliEdit_->setText(scriptengine::buildSessionCliCommand(defaultFile, sessionState_, opts));
    }
}

QString SessionScriptExportDialog::generatedScript() const
{
    return scriptEdit_ ? scriptEdit_->toPlainText() : QString();
}

QString SessionScriptExportDialog::generatedCliCommand() const
{
    return cliEdit_ ? cliEdit_->text() : QString();
}

void SessionScriptExportDialog::copyScriptToClipboard()
{
    if (QClipboard* cb = QApplication::clipboard()) {
        cb->setText(generatedScript());
        if (feedbackLabel_) feedbackLabel_->setText(i18n::tr("已复制 @script.txt 脚本内容到剪贴板。"));
    }
}

void SessionScriptExportDialog::copyCliToClipboard()
{
    if (QClipboard* cb = QApplication::clipboard()) {
        cb->setText(generatedCliCommand());
        if (feedbackLabel_) feedbackLabel_->setText(i18n::tr("已复制 Compare.com 命令行到剪贴板。"));
    }
}

void SessionScriptExportDialog::saveScriptToFile()
{
    QString base = sessionTitle_.trimmed();
    for (QChar& ch : base) {
        const ushort u = ch.unicode();
        if (u < 0x20 || ch == QLatin1Char('\\') || ch == QLatin1Char('/') || ch == QLatin1Char(':')
            || ch == QLatin1Char('*') || ch == QLatin1Char('?') || ch == QLatin1Char('"')
            || ch == QLatin1Char('<') || ch == QLatin1Char('>') || ch == QLatin1Char('|')) {
            ch = QLatin1Char('_');
        }
    }
    while (base.endsWith(QLatin1Char('.')) || base.endsWith(QLatin1Char(' '))) base.chop(1);
    const QString suggested = savedPath_.isEmpty()
        ? (base.isEmpty() ? QStringLiteral("compare_script.txt") : (base + QStringLiteral("_script.txt")))
        : savedPath_;
    QString path = QFileDialog::getSaveFileName(
        this, i18n::tr("保存自动化脚本 (@script.txt)"), suggested,
        i18n::tr("Compare 自动化脚本 (*.txt);;所有文件 (*.*)"));
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".txt");
    QString error;
    if (!atomicwriter::writeBytes(path, generatedScript().toUtf8(), &error)) {
        QMessageBox::warning(this, i18n::tr("保存脚本失败"), error);
        return;
    }
    savedPath_ = path;
    if (cliEdit_) {
        cliEdit_->setText(scriptengine::buildSessionCliCommand(savedPath_, sessionState_, currentOptions()));
    }
    if (feedbackLabel_) {
        feedbackLabel_->setText(i18n::tr("已保存脚本：%1").arg(QDir::toNativeSeparators(savedPath_)));
    }
}
