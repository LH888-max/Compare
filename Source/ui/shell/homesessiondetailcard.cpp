#include "homesessiondetailcard.h"
#include "workflowux.h"
#include "i18n.h"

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

    titleLabel_ = new QLabel(i18n::tr("选择或新建会话"), this);
    titleLabel_->setObjectName(QStringLiteral("homeSelectedSessionTitle"));
    titleLabel_->setProperty("homeCardTitle", true);
    titleRow->addWidget(titleLabel_);

    typeBadge_ = new QLabel(this);
    typeBadge_->setProperty("homeBadge", true);
    typeBadge_->setVisible(false);
    titleRow->addWidget(typeBadge_);

    folderRuleBadge_ = new QLabel(this);
    folderRuleBadge_->setObjectName(QStringLiteral("homeSelectedFolderRuleBadge"));
    folderRuleBadge_->setProperty("homeBadge", true);
    folderRuleBadge_->setVisible(false);
    titleRow->addWidget(folderRuleBadge_);
    titleRow->addStretch(1);
    infoCol->addLayout(titleRow);

    emptyTypeLabel_ = new QLabel(
        i18n::tr("从左侧列表选择最近会话继续，或直接拖入两个文件/文件夹发起比较。"),
        this);
    emptyTypeLabel_->setObjectName(QStringLiteral("homeSelectedSessionType"));
    emptyTypeLabel_->setProperty("role", QStringLiteral("mutedHint"));
    emptyTypeLabel_->setWordWrap(true);
    emptyTypeLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    infoCol->addWidget(emptyTypeLabel_);

    pathsContainer_ = new QWidget(this);
    auto* pathsCol = new QVBoxLayout(pathsContainer_);
    pathsCol->setContentsMargins(0, 0, 0, 0);
    pathsCol->setSpacing(2);

    leftPathLabel_ = new ElidedPathLabel(i18n::tr("左：—"), pathsContainer_);
    leftPathLabel_->setObjectName(QStringLiteral("homeSelectedLeftPath"));
    leftPathLabel_->setProperty("role", QStringLiteral("mutedHint"));

    rightPathLabel_ = new ElidedPathLabel(i18n::tr("右：—"), pathsContainer_);
    rightPathLabel_->setObjectName(QStringLiteral("homeSelectedRightPath"));
    rightPathLabel_->setProperty("role", QStringLiteral("mutedHint"));

    pathsCol->addWidget(leftPathLabel_);
    pathsCol->addWidget(rightPathLabel_);
    pathsContainer_->setVisible(false);
    infoCol->addWidget(pathsContainer_);

    topRow->addLayout(infoCol, 1);

    auto* btnRow = new QHBoxLayout();
    btnRow->setContentsMargins(0, 0, 0, 0);
    btnRow->setSpacing(8);

    openBtn_ = new QPushButton(i18n::tr("打开"), this);
    openBtn_->setObjectName(QStringLiteral("homeOpenSelectedSession"));
    openBtn_->setProperty("primaryAction", true);
    openBtn_->setMinimumSize(84, 32);
    openBtn_->setFocusPolicy(Qt::StrongFocus);
    openBtn_->setAccessibleName(i18n::tr("打开所选会话"));
    openBtn_->setEnabled(false);
    connect(openBtn_, &QPushButton::clicked, this, [this]() {
        if (hasSelection_) {
            emit openRequested(selectedGroup_, entry_.value(QStringLiteral("sourceIndex")).toInt());
        }
    });
    btnRow->addWidget(openBtn_);

    editBtn_ = new QPushButton(i18n::tr("编辑"), this);
    editBtn_->setObjectName(QStringLiteral("homeEditSelectedSession"));
    editBtn_->setMinimumSize(74, 32);
    editBtn_->setFocusPolicy(Qt::StrongFocus);
    editBtn_->setAccessibleName(i18n::tr("编辑所选保存会话"));
    editBtn_->setEnabled(false);
    editBtn_->setToolTip(i18n::tr("请选择可用的保存会话"));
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
    nameEdit_->setAccessibleName(i18n::tr("保存会话名称"));
    savedLayout->addWidget(nameEdit_, 1);

    renameBtn_ = new QPushButton(i18n::tr("重命名"), savedActionsRow_);
    renameBtn_->setObjectName(QStringLiteral("homeRenameSelectedSession"));
    renameBtn_->setMinimumSize(74, 32);
    connect(renameBtn_, &QPushButton::clicked, this, [this]() {
        if (hasSelection_) {
            emit renameRequested(entry_.value(QStringLiteral("sourceIndex")).toInt(),
                                 nameEdit_->text());
        }
    });
    savedLayout->addWidget(renameBtn_);

    lockBtn_ = new QPushButton(i18n::tr("锁定"), savedActionsRow_);
    lockBtn_->setObjectName(QStringLiteral("homeLockSelectedSession"));
    lockBtn_->setMinimumSize(66, 32);
    connect(lockBtn_, &QPushButton::clicked, this, [this]() {
        if (hasSelection_) {
            emit lockRequested(entry_.value(QStringLiteral("sourceIndex")).toInt(),
                               !entry_.value(QStringLiteral("locked")).toBool());
        }
    });
    savedLayout->addWidget(lockBtn_);

    inheritBtn_ = new QPushButton(i18n::tr("继承规则"), savedActionsRow_);
    inheritBtn_->setObjectName(QStringLiteral("homeInheritRulesSelectedSession"));
    inheritBtn_->setCheckable(true);
    inheritBtn_->setMinimumSize(82, 32);
    inheritBtn_->setToolTip(i18n::tr("切换是否继承所属多级分组的过滤/比较规则"));
    connect(inheritBtn_, &QPushButton::clicked, this, [this](bool checked) {
        if (hasSelection_) {
            emit inheritRulesToggled(entry_.value(QStringLiteral("sourceIndex")).toInt(), checked);
        }
    });
    savedLayout->addWidget(inheritBtn_);

    deleteBtn_ = new QPushButton(i18n::tr("删除"), savedActionsRow_);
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
        : i18n::tr("选择或新建会话");
    const QString type = entry_.value(QStringLiteral("type")).toString();
    const QString leftPath = entry_.value(QStringLiteral("leftPath")).toString();
    const QString rightPath = entry_.value(QStringLiteral("rightPath")).toString();

    titleLabel_->setText(title);
    typeBadge_->setText(type);
    typeBadge_->setVisible(hasSelection_ && !type.isEmpty());
    const QString folder = entry_.value(QStringLiteral("folder")).toString();
    const bool inheritRules = entry_.value(QStringLiteral("inheritFolderRules"), true).toBool();
    const int inhCount = entry_.value(QStringLiteral("inheritedRuleCount")).toInt(0);
    if (isSaved && hasSelection_ && !folder.isEmpty()) {
        folderRuleBadge_->setText(inheritRules && inhCount > 0
                                      ? i18n::tr("%1 · 继承 %2 项规则").arg(folder).arg(inhCount)
                                      : (inheritRules ? i18n::tr("分组：%1").arg(folder)
                                                      : i18n::tr("%1 · 独立规则").arg(folder)));
        folderRuleBadge_->setToolTip(
            inheritRules
                ? i18n::tr("当前会话自动继承所属分组的过滤与比较规则；修改分组规则后，组内会话会同步生效。")
                : i18n::tr("当前会话使用独立规则，不随所属分组规则变化而改动。"));
        folderRuleBadge_->setVisible(true);
    } else {
        folderRuleBadge_->setVisible(false);
    }
    emptyTypeLabel_->setVisible(!hasSelection_);
    pathsContainer_->setVisible(hasSelection_);

    const QString leftDisplay = !leftPath.isEmpty()
        ? i18n::tr("左：") + leftPath
        : i18n::tr("左：—");
    const QString rightDisplay = !rightPath.isEmpty()
        ? i18n::tr("右：") + rightPath
        : i18n::tr("右：—");
    static_cast<ElidedPathLabel*>(leftPathLabel_)->setFullText(leftDisplay);
    static_cast<ElidedPathLabel*>(rightPathLabel_)->setFullText(rightDisplay);

    openBtn_->setEnabled(available);
    editBtn_->setVisible(isSaved || !hasSelection_);
    editBtn_->setEnabled(isSaved && available);
    editBtn_->setToolTip(editBtn_->isEnabled()
                             ? i18n::tr("载入参数页，修改后按 Ctrl+S 保存")
                             : i18n::tr("请选择可用的保存会话"));

    savedActionsRow_->setVisible(isSaved && hasSelection_);
    if (selectionChanged || nameEdit_->text() != title) {
        nameEdit_->setText(hasSelection_ ? title : QString());
    }
    renameBtn_->setEnabled(isSaved && available && !locked);
    lockBtn_->setText(locked ? i18n::tr("解锁") : i18n::tr("锁定"));
    lockBtn_->setEnabled(isSaved && available);
    inheritBtn_->setChecked(inheritRules);
    inheritBtn_->setText(inheritRules ? i18n::tr("继承规则") : i18n::tr("独立规则"));
    inheritBtn_->setToolTip(
        inheritRules
            ? i18n::tr("已开启「继承规则」：沿用所属分组的过滤与比较规则，点击可改为仅本会话独立的规则")
            : i18n::tr("当前为「独立规则」：不受所属分组规则影响，点击可恢复继承分组规则"));
    inheritBtn_->setEnabled(isSaved && available && !locked);
    deleteBtn_->setEnabled(isSaved && hasSelection_ && !locked);
}

void HomeSessionDetailCard::applyTheme()
{
    update();
}
