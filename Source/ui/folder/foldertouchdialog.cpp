#include "foldertouchdialog.h"
#include "preferencesbus.h"
#include "i18n.h"

#include <QComboBox>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace {

QFrame* makeDivider(QWidget* parent)
{
    auto* line = new QFrame(parent);
    line->setProperty("unifiedDivider", true);
    line->setFrameShape(QFrame::HLine);
    return line;
}

QFrame* makeUnifiedGroup(QWidget* parent, QVBoxLayout** outLayout)
{
    auto* box = new QFrame(parent);
    box->setProperty("unifiedGroup", true);
    auto* lay = new QVBoxLayout(box);
    lay->setContentsMargins(14, 10, 14, 10);
    lay->setSpacing(8);
    if (outLayout) *outLayout = lay;
    return box;
}

QLabel* makeGroupHeader(const QString& title, QWidget* parent)
{
    auto* lbl = new QLabel(title, parent);
    lbl->setProperty("role", QStringLiteral("groupHeader"));
    return lbl;
}
} // namespace

FolderTouchDialog::FolderTouchDialog(int selectedCount, QWidget* parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("folderTouchDialog"));
    setWindowTitle(i18n::tr("修改时间戳与属性"));
    PreferencesBus::bindHelpShortcut(this, QStringLiteral("folder_compare"), QStringLiteral("file_ops"));
    setWindowModality(Qt::WindowModal);
    resize(460, 380);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(18, 16, 18, 16);
    lay->setSpacing(10);

    auto* intro = new QLabel(i18n::tr("已选 %1 个文件条目，请选择操作方式：").arg(selectedCount), this);
    intro->setProperty("role", QStringLiteral("strongTitle"));
    lay->addWidget(intro);

    // Unified scope & attribute group
    QVBoxLayout* scopeLay = nullptr;
    auto* scopeBox = makeUnifiedGroup(this, &scopeLay);
    auto* sideRow = new QHBoxLayout;
    sideRow->addWidget(new QLabel(i18n::tr("作用范围"), scopeBox), 1);
    sideCombo_ = new QComboBox(scopeBox);
    sideCombo_->setObjectName(QStringLiteral("touchSideCombo"));
    sideCombo_->setMinimumWidth(164);
    sideCombo_->addItems({i18n::tr("左右两侧"), i18n::tr("仅左侧 (A)"), i18n::tr("仅右侧 (B)")});
    sideRow->addWidget(sideCombo_);
    scopeLay->addLayout(sideRow);
    scopeLay->addWidget(makeDivider(scopeBox));
    auto* attrRow = new QHBoxLayout;
    attrRow->addWidget(new QLabel(i18n::tr("只读属性"), scopeBox), 1);
    readOnlyCombo_ = new QComboBox(scopeBox);
    readOnlyCombo_->setObjectName(QStringLiteral("touchReadOnlyCombo"));
    readOnlyCombo_->setMinimumWidth(164);
    readOnlyCombo_->addItems({i18n::tr("保持不变"), i18n::tr("设为只读"), i18n::tr("清除只读（可写）")});
    attrRow->addWidget(readOnlyCombo_);
    scopeLay->addLayout(attrRow);
    lay->addWidget(makeGroupHeader(i18n::tr("范围与属性"), this));
    lay->addWidget(scopeBox);

    // Unified modification time group (zero QGroupBox!)
    QVBoxLayout* timeLay = nullptr;
    auto* timeBox = makeUnifiedGroup(this, &timeLay);
    rbKeepTime_ = new QRadioButton(i18n::tr("保持原修改时间不变"), timeBox);
    rbNow_ = new QRadioButton(i18n::tr("设为当前时间"), timeBox);
    rbCopyL2R_ = new QRadioButton(i18n::tr("复制左侧时间到右侧 (A → B)"), timeBox);
    rbCopyR2L_ = new QRadioButton(i18n::tr("复制右侧时间到左侧 (B → A)"), timeBox);
    rbCustom_ = new QRadioButton(i18n::tr("设为指定时间"), timeBox);
    dtEdit_ = new QDateTimeEdit(QDateTime::currentDateTime(), timeBox);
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
    lay->addWidget(makeGroupHeader(i18n::tr("修改时间"), this));
    lay->addWidget(timeBox);

    lay->addStretch(1);

    auto* btnRow = new QHBoxLayout;
    btnRow->addStretch();
    auto* cancelBtn = new QPushButton(i18n::tr("取消"), this);
    auto* okBtn = new QPushButton(i18n::tr("应用"), this);
    okBtn->setObjectName(QStringLiteral("touchOkButton"));
    okBtn->setProperty("primaryAction", true);
    okBtn->setDefault(true);
    connect(okBtn, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(okBtn);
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
