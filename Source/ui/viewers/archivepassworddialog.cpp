#include "archivepassworddialog.h"
#include "preferencesbus.h"
#include "toggleswitch.h"
#include "i18n.h"

#include <QCheckBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>


ArchivePasswordDialog::ArchivePasswordDialog(const QString& archivePath,
                                             const QString& errorMessage,
                                             QWidget* parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("archivePasswordDialog"));
    setWindowTitle(i18n::tr("输入压缩包密码"));
    PreferencesBus::bindHelpShortcut(this, QStringLiteral("special_viewers"), QStringLiteral("archive"));
    setWindowModality(Qt::WindowModal);
    setMinimumWidth(420);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(10);

    const QFileInfo fi(archivePath);
    const QString displayName = fi.fileName().isEmpty() ? archivePath : fi.fileName();
    targetLabel_ = new QLabel(i18n::tr("压缩包“%1”已加密，请输入密码以解密内容：").arg(displayName), this);
    targetLabel_->setObjectName(QStringLiteral("archivePasswordTarget"));
    targetLabel_->setWordWrap(true);
    root->addWidget(targetLabel_);

    errorLabel_ = new QLabel(errorMessage, this);
    errorLabel_->setObjectName(QStringLiteral("archivePasswordError"));
    errorLabel_->setProperty("role", QStringLiteral("dangerBanner"));
    errorLabel_->setWordWrap(true);
    errorLabel_->setVisible(!errorMessage.trimmed().isEmpty());
    root->addWidget(errorLabel_);

    passwordEdit_ = new QLineEdit(this);
    passwordEdit_->setObjectName(QStringLiteral("archivePasswordEdit"));
    passwordEdit_->setEchoMode(QLineEdit::Password);
    passwordEdit_->setPlaceholderText(i18n::tr("请输入压缩包密码"));
    passwordEdit_->setClearButtonEnabled(true);
    root->addWidget(passwordEdit_);

    revealCheck_ = new ToggleSwitch(i18n::tr("显示密码"), this);
    revealCheck_->setObjectName(QStringLiteral("archivePasswordReveal"));
    root->addWidget(revealCheck_);

    auto* hintLabel = new QLabel(
        i18n::tr("密码仅保存在当前标签页内存中，不会写入磁盘、设置项或会话文件。"),
        this);
    hintLabel->setObjectName(QStringLiteral("archivePasswordHint"));
    hintLabel->setProperty("role", QStringLiteral("mutedHint"));
    hintLabel->setWordWrap(true);
    root->addWidget(hintLabel);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->setSpacing(8);
    buttonRow->addStretch(1);

    auto* cancelButton = new QPushButton(i18n::tr("取消"), this);
    cancelButton->setObjectName(QStringLiteral("archivePasswordCancel"));
    okButton_ = new QPushButton(i18n::tr("解锁"), this);
    okButton_->setObjectName(QStringLiteral("archivePasswordOk"));
    okButton_->setProperty("primaryAction", true);
    okButton_->setDefault(true);
    okButton_->setEnabled(false);

    buttonRow->addWidget(cancelButton);
    buttonRow->addWidget(okButton_);
    root->addLayout(buttonRow);

    connect(revealCheck_, &QCheckBox::toggled, this, [this](bool visible) {
        passwordEdit_->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
    });
    connect(passwordEdit_, &QLineEdit::textChanged, this, [this](const QString& value) {
        okButton_->setEnabled(!value.isEmpty());
    });
    connect(passwordEdit_, &QLineEdit::returnPressed, this, [this]() {
        if (!passwordEdit_->text().isEmpty()) {
            accept();
        }
    });
    connect(cancelButton, &QPushButton::clicked, this, [this]() {
        clearSensitiveInput();
        reject();
    });
    connect(okButton_, &QPushButton::clicked, this, [this]() {
        if (!passwordEdit_->text().isEmpty()) {
            accept();
        }
    });

    passwordEdit_->setFocus();
}

ArchivePasswordDialog::~ArchivePasswordDialog()
{
    clearSensitiveInput();
}

QString ArchivePasswordDialog::password() const
{
    return passwordEdit_ ? passwordEdit_->text() : QString();
}

void ArchivePasswordDialog::clearSensitiveInput()
{
    if (passwordEdit_) {
        passwordEdit_->clear();
    }
}

bool ArchivePasswordDialog::promptPassword(QWidget* parent,
                                           const QString& archivePath,
                                           const QString& errorMessage,
                                           QString* passwordOut)
{
    if (passwordOut) passwordOut->clear();
    ArchivePasswordDialog dialog(archivePath, errorMessage, parent);
    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }
    const QString entered = dialog.password();
    if (entered.isEmpty()) {
        return false;
    }
    if (passwordOut) *passwordOut = entered;
    return true;
}
