#include "homesessiondetailcard.h"
#include "workflowux.h"

#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QStyle>
#include <QVBoxLayout>

namespace {

class ElidedPathLabel final : public QLabel {
public:
    explicit ElidedPathLabel(const QString& initial, QWidget* parent = nullptr)
        : QLabel(initial, parent), fullText_(initial)
    {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }

    void setFullText(const QString& value)
    {
        fullText_ = value;
        setToolTip(value);
        updateElided();
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QLabel::resizeEvent(event);
        updateElided();
    }

private:
    void updateElided()
    {
        const int avail = contentsRect().width();
        if (avail <= 4) {
            QLabel::setText(fullText_);
            return;
        }
        QLabel::setText(workflowux::elidePathMiddle(fullText_, fontMetrics(), avail));
    }

    QString fullText_;
};

} // namespace

HomeSessionDetailCard::HomeSessionDetailCard(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("homeSessionDetailCard"));
    setProperty("homeCard", true);
    setProperty("bfcThemeAware", true);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(14, 12, 14, 12);
    rootLayout->setSpacing(10);

    auto* topRow = new QHBoxLayout();
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(14);

    auto* infoCol = new QVBoxLayout();
    infoCol->setContentsMargins(0, 0, 0, 0);
    infoCol->setSpacing(4);

    auto* titleRow = new QHBoxLayout();
    titleRow->setContentsMargins(0, 0, 0, 0);
    titleRow->setSpacing(8);

    titleLabel_ = new QLabel(QString::fromUtf8("选择或新建会话"), this);
    titleLabel_->setObjectName(QStringLiteral("homeSelectedSessionTitle"));
    titleLabel_->setProperty("homeCardTitle", true);
    titleRow->addWidget(titleLabel_);

    typeBadge_ = new QLabel(this);
    typeBadge_->setProperty("homeBadge", true);
    typeBadge_->setVisible(false);
    titleRow->addWidget(typeBadge_);
    titleRow->addStretch(1);
    infoCol->addLayout(titleRow);

    emptyTypeLabel_ = new QLabel(
        QString::fromUtf8("从左侧列表选择最近会话继续，或直接拖入两个文件/文件夹发起比较。"),
        this);
    emptyTypeLabel_->setObjectName(QStringLiteral("homeSelectedSessionType"));
    emptyTypeLabel_->setProperty("mutedHint", true);
    emptyTypeLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    infoCol->addWidget(emptyTypeLabel_);

    pathsContainer_ = new QWidget(this);
    auto* pathsCol = new QVBoxLayout(pathsContainer_);
    pathsCol->setContentsMargins(0, 0, 0, 0);
    pathsCol->setSpacing(2);

    leftPathLabel_ = new ElidedPathLabel(QString::fromUtf8("左：—"), pathsContainer_);
    leftPathLabel_->setObjectName(QStringLiteral("homeSelectedLeftPath"));
    leftPathLabel_->setProperty("mutedHint", true);

    rightPathLabel_ = new ElidedPathLabel(QString::fromUtf8("右：—"), pathsContainer_);
    rightPathLabel_->setObjectName(QStringLiteral("homeSelectedRightPath"));
    rightPathLabel_->setProperty("mutedHint", true);

    pathsCol->addWidget(leftPathLabel_);
    pathsCol->addWidget(rightPathLabel_);
    pathsContainer_->setVisible(false);
    infoCol->addWidget(pathsContainer_);

    topRow->addLayout(infoCol, 1);

    auto* btnRow = new QHBoxLayout();
    btnRow->setContentsMargins(0, 0, 0, 0);
    btnRow->setSpacing(8);

    openBtn_ = new QPushButton(QString::fromUtf8("打开"), this);
    openBtn_->setObjectName(QStringLiteral("homeOpenSelectedSession"));
    openBtn_->setProperty("dialogPrimaryAction", true);
    openBtn_->setMinimumSize(84, 32);
    openBtn_->setFocusPolicy(Qt::StrongFocus);
    openBtn_->setAccessibleName(QString::fromUtf8("打开所选会话"));
    openBtn_->setEnabled(false);
    connect(openBtn_, &QPushButton::clicked, this, [this]() {
        if (hasSelection_) {
            emit openRequested(selectedGroup_, entry_.value(QStringLiteral("sourceIndex")).toInt());
        }
    });
    btnRow->addWidget(openBtn_);

    editBtn_ = new QPushButton(QString::fromUtf8("编辑"), this);
    editBtn_->setObjectName(QStringLiteral("homeEditSelectedSession"));
    editBtn_->setMinimumSize(74, 32);
    editBtn_->setFocusPolicy(Qt::StrongFocus);
    editBtn_->setAccessibleName(QString::fromUtf8("编辑所选保存会话"));
    editBtn_->setEnabled(false);
    editBtn_->setToolTip(QString::fromUtf8("请选择可用的保存会话"));
    connect(editBtn_, &QPushButton::clicked, this, [this]() {
        if (hasSelection_) {
            emit editRequested(selectedGroup_, entry_.value(QStringLiteral("sourceIndex")).toInt());
        }
    });
    btnRow->addWidget(editBtn_);

    topRow->addLayout(btnRow, 0);
    rootLayout->addLayout(topRow);

    savedActionsRow_ = new QWidget(this);
    auto* savedLayout = new QHBoxLayout(savedActionsRow_);
    savedLayout->setContentsMargins(0, 0, 0, 0);
    savedLayout->setSpacing(8);

    nameEdit_ = new QLineEdit(savedActionsRow_);
    nameEdit_->setObjectName(QStringLiteral("homeSessionNameEdit"));
    nameEdit_->setMinimumHeight(32);
    nameEdit_->setMaxLength(128);
    nameEdit_->setAccessibleName(QString::fromUtf8("保存会话名称"));
    savedLayout->addWidget(nameEdit_, 1);

    renameBtn_ = new QPushButton(QString::fromUtf8("重命名"), savedActionsRow_);
    renameBtn_->setObjectName(QStringLiteral("homeRenameSelectedSession"));
    renameBtn_->setMinimumSize(74, 32);
    connect(renameBtn_, &QPushButton::clicked, this, [this]() {
        if (hasSelection_) {
            emit renameRequested(entry_.value(QStringLiteral("sourceIndex")).toInt(),
                                 nameEdit_->text());
        }
    });
    savedLayout->addWidget(renameBtn_);

    lockBtn_ = new QPushButton(QString::fromUtf8("锁定"), savedActionsRow_);
    lockBtn_->setObjectName(QStringLiteral("homeLockSelectedSession"));
    lockBtn_->setMinimumSize(66, 32);
    connect(lockBtn_, &QPushButton::clicked, this, [this]() {
        if (hasSelection_) {
            emit lockRequested(entry_.value(QStringLiteral("sourceIndex")).toInt(),
                               !entry_.value(QStringLiteral("locked")).toBool());
        }
    });
    savedLayout->addWidget(lockBtn_);

    deleteBtn_ = new QPushButton(QString::fromUtf8("删除"), savedActionsRow_);
    deleteBtn_->setObjectName(QStringLiteral("homeDeleteSelectedSession"));
    deleteBtn_->setProperty("dangerAction", true);
    deleteBtn_->setMinimumSize(66, 32);
    connect(deleteBtn_, &QPushButton::clicked, this, [this]() {
        if (hasSelection_) {
            emit deleteRequested(entry_.value(QStringLiteral("sourceIndex")).toInt());
        }
    });
    savedLayout->addWidget(deleteBtn_);

    savedActionsRow_->setVisible(false);
    rootLayout->addWidget(savedActionsRow_);
}

void HomeSessionDetailCard::setSelection(const QString& group,
                                         int index,
                                         const QVariantMap& entry,
                                         bool hasSelection)
{
    const bool selectionChanged = (group != selectedGroup_ || index != selectedIndex_
                                   || hasSelection != hasSelection_);
    selectedGroup_ = group;
    selectedIndex_ = index;
    entry_ = hasSelection ? entry : QVariantMap{};
    hasSelection_ = hasSelection;

    const bool isSaved = (selectedGroup_ == QLatin1String("saved"));
    const bool available = hasSelection_ && entry_.value(QStringLiteral("available")).toBool();
    const bool locked = hasSelection_ && entry_.value(QStringLiteral("locked")).toBool();

    const QString title = hasSelection_
        ? entry_.value(QStringLiteral("title")).toString()
        : QString::fromUtf8("选择或新建会话");
    const QString type = entry_.value(QStringLiteral("type")).toString();
    const QString leftPath = entry_.value(QStringLiteral("leftPath")).toString();
    const QString rightPath = entry_.value(QStringLiteral("rightPath")).toString();

    titleLabel_->setText(title);
    typeBadge_->setText(type);
    typeBadge_->setVisible(hasSelection_ && !type.isEmpty());
    emptyTypeLabel_->setVisible(!hasSelection_);
    pathsContainer_->setVisible(hasSelection_);

    const QString leftDisplay = !leftPath.isEmpty()
        ? QString::fromUtf8("左：") + leftPath
        : QString::fromUtf8("左：—");
    const QString rightDisplay = !rightPath.isEmpty()
        ? QString::fromUtf8("右：") + rightPath
        : QString::fromUtf8("右：—");
    static_cast<ElidedPathLabel*>(leftPathLabel_)->setFullText(leftDisplay);
    static_cast<ElidedPathLabel*>(rightPathLabel_)->setFullText(rightDisplay);

    openBtn_->setEnabled(available);
    editBtn_->setVisible(isSaved || !hasSelection_);
    editBtn_->setEnabled(isSaved && available);
    editBtn_->setToolTip(editBtn_->isEnabled()
                             ? QString::fromUtf8("载入参数页，修改后按 Ctrl+S 保存")
                             : QString::fromUtf8("请选择可用的保存会话"));

    savedActionsRow_->setVisible(isSaved && hasSelection_);
    if (selectionChanged || nameEdit_->text() != title) {
        nameEdit_->setText(hasSelection_ ? title : QString());
    }
    renameBtn_->setEnabled(isSaved && available && !locked);
    lockBtn_->setText(locked ? QString::fromUtf8("解锁") : QString::fromUtf8("锁定"));
    lockBtn_->setEnabled(isSaved && available);
    deleteBtn_->setEnabled(isSaved && hasSelection_ && !locked);
}

void HomeSessionDetailCard::applyTheme()
{
    update();
}
