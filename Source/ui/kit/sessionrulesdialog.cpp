#include "sessionrulesdialog.h"
#include "apptheme.h"
#include "iworkflowpage.h"
#include "preferencesbus.h"
#include "sessiondefaults.h"
#include "i18n.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

SessionRulesDialog::SessionRulesDialog(const QString& title, QWidget* parent)
    : QDialog(parent),
      tabBar_(new QTabBar(this)),
      stack_(new QStackedWidget(this)),
      applyScopeLabel_(new QLabel(i18n::tr("应用于："), this)),
      applyScopeCombo_(new QComboBox(this)),
      applyButton_(new QPushButton(i18n::tr("应用"), this)),
      cancelButton_(new QPushButton(i18n::tr("取消"), this)),
      okButton_(new QPushButton(i18n::tr("确定"), this))
{
    setObjectName(QStringLiteral("sessionRulesDialog"));
    setWindowTitle(title);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setModal(false);
    setMinimumWidth(580);
    resize(620, 440);

    tabBar_->setObjectName(QStringLiteral("sessionRulesTabs"));
    tabBar_->setExpanding(false);
    tabBar_->setDrawBase(false);
    tabBar_->setUsesScrollButtons(false);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 14);
    root->setSpacing(10);

    auto* tabWrap = new QHBoxLayout;
    tabWrap->setContentsMargins(0, 0, 0, 0);
    tabWrap->addStretch(1);
    tabWrap->addWidget(tabBar_);
    tabWrap->addStretch(1);
    root->addLayout(tabWrap);

    root->addWidget(stack_, 1);

    auto* divider = new QFrame(this);
    divider->setProperty("unifiedDivider", true);
    root->addWidget(divider);

    auto* footer = new QHBoxLayout;
    footer->setContentsMargins(0, 2, 0, 0);
    footer->setSpacing(8);
    helpButton_ = new QToolButton(this);
    helpButton_->setObjectName(QStringLiteral("sessionRulesHelpButton"));
    helpButton_->setIcon(apptheme::icon(apptheme::IconId::Help));
    helpButton_->setIconSize(QSize(15, 15));
    helpButton_->setFixedSize(28, 28);
    helpButton_->setAutoRaise(true);
    helpButton_->setToolTip(i18n::tr("查看此规则的帮助说明 (F1)"));
    helpButton_->setAccessibleName(i18n::tr("规则帮助"));
    applyScopeLabel_->setObjectName(QStringLiteral("sessionRulesApplyScopeLabel"));
    applyScopeLabel_->setProperty("role", QStringLiteral("mutedHint"));
    applyScopeCombo_->setObjectName(QStringLiteral("sessionRulesApplyScope"));
    applyScopeCombo_->addItem(i18n::tr("仅用于当前视图"),
                              static_cast<int>(ApplyScope::CurrentViewOnly));
    applyScopeCombo_->addItem(i18n::tr("同时设为以后默认"),
                              static_cast<int>(ApplyScope::AlsoUpdateDefault));
    applyScopeCombo_->setToolTip(
        i18n::tr("选择规则应用范围：仅影响当前标签页，或同时保存为新建此类会话的默认规则"));
    applyButton_->setObjectName(QStringLiteral("sessionRulesApplyButton"));
    applyButton_->setToolTip(i18n::tr("立即应用当前规则并保持窗口打开以便继续微调"));
    cancelButton_->setObjectName(QStringLiteral("sessionRulesCancelButton"));
    okButton_->setObjectName(QStringLiteral("sessionRulesOkButton"));
    okButton_->setProperty("primaryAction", true);
    okButton_->setDefault(true);
    const bool hasWorkflow = (resolveWorkflowPage() != nullptr);
    applyScopeLabel_->setVisible(hasWorkflow);
    applyScopeCombo_->setVisible(hasWorkflow);
    footer->addWidget(helpButton_);
    footer->addWidget(applyScopeLabel_);
    footer->addWidget(applyScopeCombo_);
    footer->addStretch(1);
    footer->addWidget(cancelButton_);
    footer->addWidget(applyButton_);
    footer->addWidget(okButton_);
    root->addLayout(footer);

    auto resolveRulesHelpTarget = [this]() -> QPair<QString, QString> {
        QString anchor;
        if (const IWorkflowPage* wf = resolveWorkflowPage()) {
            const QString wfId = wf->workflowId().trimmed().toLower();
            if (!wfId.isEmpty()) {
                anchor = QStringLiteral("rules_") + wfId;
            }
        }
        return qMakePair(QStringLiteral("session_rules"), anchor);
    };
    connect(helpButton_, &QToolButton::clicked, this, [resolveRulesHelpTarget]() {
        const auto dest = resolveRulesHelpTarget();
        PreferencesBus::instance().requestHelp(dest.first, dest.second);
    });
    PreferencesBus::bindHelpShortcut(this, resolveRulesHelpTarget);

    connect(tabBar_, &QTabBar::currentChanged, stack_, &QStackedWidget::setCurrentIndex);
    connect(applyButton_, &QPushButton::clicked, this, [this]() { applyCurrentChanges(false); });
    connect(cancelButton_, &QPushButton::clicked, this, &QDialog::reject);
    connect(okButton_, &QPushButton::clicked, this, &QDialog::accept);
    syncTabBarVisibility();
}

int SessionRulesDialog::addTab(const QString& label, QWidget* pageWidget)
{
    if (!pageWidget) {
        return -1;
    }
    auto* scroll = new QScrollArea(stack_);
    scroll->setProperty("borderlessScroll", true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setFocusPolicy(Qt::NoFocus);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    auto* holder = new QWidget(scroll);
    auto* holderLayout = new QVBoxLayout(holder);
    holderLayout->setContentsMargins(2, 4, 2, 6);
    holderLayout->setSpacing(10);
    pageWidget->setParent(holder);
    pageWidget->setVisible(true);
    holderLayout->addWidget(pageWidget);
    holderLayout->addStretch(1);
    scroll->setWidget(holder);

    const int idx = stack_->addWidget(scroll);
    tabBar_->addTab(label);
    syncTabBarVisibility();
    return idx;
}

void SessionRulesDialog::setCurrentTab(int index)
{
    if (tabBar_ && index >= 0 && index < tabBar_->count()) {
        tabBar_->setCurrentIndex(index);
    }
}

int SessionRulesDialog::currentTab() const
{
    return tabBar_ ? tabBar_->currentIndex() : -1;
}

void SessionRulesDialog::setApplyHandler(std::function<void()> onApply)
{
    applyHandler_ = std::move(onApply);
}

SessionRulesDialog::ApplyScope SessionRulesDialog::applyScope() const
{
    if (!applyScopeCombo_) return ApplyScope::CurrentViewOnly;
    return static_cast<ApplyScope>(applyScopeCombo_->currentData().toInt());
}

void SessionRulesDialog::setApplyScope(ApplyScope scope)
{
    if (!applyScopeCombo_) return;
    const int idx = applyScopeCombo_->findData(static_cast<int>(scope));
    if (idx >= 0) applyScopeCombo_->setCurrentIndex(idx);
}

IWorkflowPage* SessionRulesDialog::resolveWorkflowPage() const
{
    QWidget* p = parentWidget();
    while (p) {
        if (auto* wf = dynamic_cast<IWorkflowPage*>(p)) {
            return wf;
        }
        p = p->parentWidget();
    }
    return nullptr;
}

QWidget* SessionRulesDialog::createGroupCard(const QString& groupTitle,
                                             const QList<QWidget*>& rows,
                                             QWidget* parent)
{
    auto* section = new QWidget(parent);
    auto* sectionLayout = new QVBoxLayout(section);
    sectionLayout->setContentsMargins(0, 0, 0, 0);
    sectionLayout->setSpacing(5);

    if (!groupTitle.trimmed().isEmpty()) {
        auto* header = new QLabel(groupTitle, section);
        header->setProperty("role", QStringLiteral("groupHeader"));
        sectionLayout->addWidget(header);
    }

    auto* card = new QFrame(section);
    card->setProperty("unifiedGroup", true);
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(12, 8, 12, 8);
    cardLayout->setSpacing(6);

    bool first = true;
    for (QWidget* row : rows) {
        if (!row) {
            continue;
        }
        if (!first) {
            auto* div = new QFrame(card);
            div->setProperty("unifiedDivider", true);
            cardLayout->addWidget(div);
        }
        first = false;
        row->setParent(card);
        cardLayout->addWidget(row);
    }
    sectionLayout->addWidget(card);
    return section;
}

void SessionRulesDialog::openRules()
{
    if (!isVisible()) {
        if (applyScopeCombo_) {
            const IWorkflowPage* wf = resolveWorkflowPage();
            const bool supported = wf && sessiondefaults::supportedWorkflowIds().contains(wf->workflowId());
            if (applyScopeLabel_) applyScopeLabel_->setVisible(supported);
            applyScopeCombo_->setVisible(supported);
            applyScopeCombo_->setCurrentIndex(0);
        }
        editing_ = true;
        captureSnapshot();
        if (parentWidget()) {
            const QRect pr = parentWidget()->window()->frameGeometry();
            adjustSize();
            const QSize maxTarget(qMin(800, qMax(620, pr.width() - 48)),
                                  qMin(660, qMax(360, pr.height() - 48)));
            const QSize target = sizeHint().expandedTo(size()).boundedTo(maxTarget);
            resize(qMax(target.width(), 580), qMax(target.height(), 280));
            move(pr.center() - QPoint(width() / 2, height() / 2));
        }
        show();
    }
    raise();
    activateWindow();
}

void SessionRulesDialog::applyCurrentChanges(bool closingDialog)
{
    const ApplyScope scope = applyScope();
    const bool prevEditing = editing_;
    editing_ = false;
    if (applyHandler_) {
        applyHandler_();
    }
    if (scope == ApplyScope::AlsoUpdateDefault) {
        if (IWorkflowPage* wf = resolveWorkflowPage()) {
            const QString wfId = wf->workflowId();
            if (sessiondefaults::saveDefaultState(wfId, wf->workflowSessionState())) {
                emit defaultsUpdated(wfId);
            }
        }
    }
    if (!closingDialog) {
        editing_ = prevEditing;
        captureSnapshot();
    }
}

void SessionRulesDialog::reject()
{
    editing_ = false;
    restoreSnapshot();
    QDialog::reject();
    if (parentWidget() && parentWidget()->window()) {
        parentWidget()->window()->activateWindow();
    }
}

void SessionRulesDialog::accept()
{
    editing_ = false;
    snapshot_.clear();
    QDialog::accept();
    if (parentWidget() && parentWidget()->window()) {
        parentWidget()->window()->activateWindow();
    }
    applyCurrentChanges(true);
}

void SessionRulesDialog::captureSnapshot()
{
    snapshot_.clear();
    const QList<QWidget*> children = stack_->findChildren<QWidget*>();
    for (QWidget* w : children) {
        if (auto* cb = qobject_cast<QCheckBox*>(w)) {
            snapshot_.append({w, cb->isChecked()});
        } else if (auto* rb = qobject_cast<QRadioButton*>(w)) {
            snapshot_.append({w, rb->isChecked()});
        } else if (auto* sl = qobject_cast<QSlider*>(w)) {
            snapshot_.append({w, sl->value()});
        } else if (auto* dt = qobject_cast<QDateTimeEdit*>(w)) {
            snapshot_.append({w, dt->dateTime()});
        } else if (auto* sp = qobject_cast<QSpinBox*>(w)) {
            snapshot_.append({w, sp->value()});
        } else if (auto* dsp = qobject_cast<QDoubleSpinBox*>(w)) {
            snapshot_.append({w, dsp->value()});
        } else if (auto* combo = qobject_cast<QComboBox*>(w)) {
            snapshot_.append({w, combo->isEditable() ? QVariant(combo->currentText())
                                                     : QVariant(combo->currentIndex())});
        } else if (auto* lw = qobject_cast<QListWidget*>(w)) {
            QVariantList states;
            states.reserve(lw->count());
            for (int i = 0; i < lw->count(); ++i) {
                QListWidgetItem* it = lw->item(i);
                states.append(it ? static_cast<int>(it->checkState()) : static_cast<int>(Qt::Unchecked));
            }
            snapshot_.append({w, states});
        } else if (auto* edit = qobject_cast<QLineEdit*>(w)) {
            if (!qobject_cast<QAbstractSpinBox*>(edit->parentWidget())
                && !qobject_cast<QComboBox*>(edit->parentWidget())) {
                snapshot_.append({w, edit->text()});
            }
        }
    }
}

void SessionRulesDialog::restoreSnapshot()
{
    for (const ControlSnapshot& item : std::as_const(snapshot_)) {
        QWidget* w = item.widget.data();
        if (!w) {
            continue;
        }
        const QSignalBlocker blocker(w);
        if (auto* cb = qobject_cast<QCheckBox*>(w)) {
            if (cb->isChecked() != item.value.toBool()) {
                cb->setChecked(item.value.toBool());
            }
        } else if (auto* rb = qobject_cast<QRadioButton*>(w)) {
            if (rb->isChecked() != item.value.toBool()) {
                rb->setChecked(item.value.toBool());
            }
        } else if (auto* sl = qobject_cast<QSlider*>(w)) {
            if (sl->value() != item.value.toInt()) {
                sl->setValue(item.value.toInt());
            }
        } else if (auto* dt = qobject_cast<QDateTimeEdit*>(w)) {
            const QDateTime saved = item.value.toDateTime();
            if (saved.isValid() && dt->dateTime() != saved) {
                dt->setDateTime(saved);
            }
        } else if (auto* sp = qobject_cast<QSpinBox*>(w)) {
            if (sp->value() != item.value.toInt()) {
                sp->setValue(item.value.toInt());
            }
        } else if (auto* dsp = qobject_cast<QDoubleSpinBox*>(w)) {
            if (!qFuzzyCompare(dsp->value() + 1.0, item.value.toDouble() + 1.0)) {
                dsp->setValue(item.value.toDouble());
            }
        } else if (auto* combo = qobject_cast<QComboBox*>(w)) {
            if (combo->isEditable()) {
                if (combo->currentText() != item.value.toString()) {
                    combo->setCurrentText(item.value.toString());
                }
            } else {
                const int idx = item.value.toInt();
                if (idx >= 0 && idx < combo->count() && combo->currentIndex() != idx) {
                    combo->setCurrentIndex(idx);
                }
            }
        } else if (auto* lw = qobject_cast<QListWidget*>(w)) {
            const QVariantList states = item.value.toList();
            const int count = qMin(lw->count(), static_cast<int>(states.size()));
            for (int i = 0; i < count; ++i) {
                if (QListWidgetItem* it = lw->item(i)) {
                    const auto st = static_cast<Qt::CheckState>(states.at(i).toInt());
                    if (it->checkState() != st) {
                        it->setCheckState(st);
                    }
                }
            }
        } else if (auto* edit = qobject_cast<QLineEdit*>(w)) {
            if (edit->text() != item.value.toString()) {
                edit->setText(item.value.toString());
            }
        }
    }
    snapshot_.clear();
}

void SessionRulesDialog::syncTabBarVisibility()
{
    tabBar_->setVisible(tabBar_->count() > 1);
}
