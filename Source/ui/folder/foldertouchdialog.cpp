#include "foldertouchdialog.h"

#include <QComboBox>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace {
inline QString trUtf8(const char* s) { return QString::fromUtf8(s); }
}

FolderTouchDialog::FolderTouchDialog(int selectedCount, QWidget* parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("folderTouchDialog"));
    setWindowTitle(trUtf8("修改时间戳与属性"));
    resize(440, 340);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(12, 12, 12, 12);
    lay->setSpacing(8);

    lay->addWidget(new QLabel(trUtf8("已选 %1 个文件条目，请选择操作方式：").arg(selectedCount), this));

    auto* sideRow = new QHBoxLayout;
    sideRow->addWidget(new QLabel(trUtf8("作用范围："), this));
    sideCombo_ = new QComboBox(this);
    sideCombo_->setObjectName(QStringLiteral("touchSideCombo"));
    sideCombo_->addItems({trUtf8("左右两侧"), trUtf8("仅左侧 (A)"), trUtf8("仅右侧 (B)")});
    sideRow->addWidget(sideCombo_, 1);
    lay->addLayout(sideRow);

    auto* timeGroup = new QGroupBox(trUtf8("修改时间"), this);
    auto* timeLay = new QVBoxLayout(timeGroup);
    rbKeepTime_ = new QRadioButton(trUtf8("保持原修改时间不变"), timeGroup);
    rbNow_ = new QRadioButton(trUtf8("设为当前时间"), timeGroup);
    rbCopyL2R_ = new QRadioButton(trUtf8("复制左侧时间到右侧 (A → B)"), timeGroup);
    rbCopyR2L_ = new QRadioButton(trUtf8("复制右侧时间到左侧 (B → A)"), timeGroup);
    rbCustom_ = new QRadioButton(trUtf8("设为指定时间："), timeGroup);
    dtEdit_ = new QDateTimeEdit(QDateTime::currentDateTime(), timeGroup);
    dtEdit_->setObjectName(QStringLiteral("touchDateTimeEdit"));
    dtEdit_->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    dtEdit_->setCalendarPopup(true);
    dtEdit_->setEnabled(false);
    rbNow_->setChecked(true);
    connect(rbCustom_, &QRadioButton::toggled, dtEdit_, &QDateTimeEdit::setEnabled);

    timeLay->addWidget(rbKeepTime_);
    timeLay->addWidget(rbNow_);
    timeLay->addWidget(rbCopyL2R_);
    timeLay->addWidget(rbCopyR2L_);
    auto* customRow = new QHBoxLayout;
    customRow->addWidget(rbCustom_);
    customRow->addWidget(dtEdit_, 1);
    timeLay->addLayout(customRow);
    lay->addWidget(timeGroup);

    auto* attrRow = new QHBoxLayout;
    attrRow->addWidget(new QLabel(trUtf8("只读属性："), this));
    readOnlyCombo_ = new QComboBox(this);
    readOnlyCombo_->setObjectName(QStringLiteral("touchReadOnlyCombo"));
    readOnlyCombo_->addItems({trUtf8("保持不变"), trUtf8("设为只读"), trUtf8("清除只读（可写）")});
    attrRow->addWidget(readOnlyCombo_, 1);
    lay->addLayout(attrRow);

    auto* btnRow = new QHBoxLayout;
    btnRow->addStretch();
    auto* okBtn = new QPushButton(trUtf8("应用"), this);
    okBtn->setObjectName(QStringLiteral("touchOkButton"));
    okBtn->setProperty("primaryAction", true);
    auto* cancelBtn = new QPushButton(trUtf8("取消"), this);
    okBtn->setDefault(true);
    connect(okBtn, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnRow->addWidget(okBtn);
    btnRow->addWidget(cancelBtn);
    lay->addLayout(btnRow);
}

FolderTouchOptions FolderTouchDialog::options() const
{
    FolderTouchOptions opts;
    opts.sideScope = static_cast<FolderTouchOptions::SideScope>(sideCombo_->currentIndex());
    if (rbKeepTime_->isChecked()) {
        opts.timeAction = FolderTouchOptions::TimeAction::Keep;
    } else if (rbCopyL2R_->isChecked()) {
        opts.timeAction = FolderTouchOptions::TimeAction::CopyLeftToRight;
    } else if (rbCopyR2L_->isChecked()) {
        opts.timeAction = FolderTouchOptions::TimeAction::CopyRightToLeft;
    } else if (rbCustom_->isChecked()) {
        opts.timeAction = FolderTouchOptions::TimeAction::SetCustom;
    } else {
        opts.timeAction = FolderTouchOptions::TimeAction::SetNow;
    }
    opts.customMs = dtEdit_->dateTime().toMSecsSinceEpoch();
    opts.readOnlyAction = static_cast<FolderTouchOptions::ReadOnlyAction>(readOnlyCombo_->currentIndex());
    return opts;
}
