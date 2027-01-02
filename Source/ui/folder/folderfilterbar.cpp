#include "folderfilterbar.h"
#include "settingsstore.h"
#include "i18n.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenu>
#include <QToolButton>

namespace {

constexpr int kMaxFilterHistory = 12;


QString historyKey()
{
    return QStringLiteral("folder/quickFilterHistory");
}

} // namespace

FolderFilterBar::FolderFilterBar(QWidget* parent)
    : QWidget(parent),
      combo_(new QComboBox(this)),
      presetButton_(new QToolButton(this))
{
    setObjectName(QStringLiteral("folderFilterBar"));

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    combo_->setObjectName(QStringLiteral("folderQuickFilterCombo"));
    combo_->setEditable(true);
    combo_->setInsertPolicy(QComboBox::NoInsert);
    combo_->setDuplicatesEnabled(false);
    combo_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo_->setMinimumContentsLength(10);
    combo_->setMaximumWidth(185);

    if (QLineEdit* edit = combo_->lineEdit()) {
        edit->setObjectName(QStringLiteral("folderQuickFilter"));
        edit->setPlaceholderText(i18n::tr("实时过滤文件名或通配符（如 *.cpp）..."));
        edit->setClearButtonEnabled(true);
        connect(edit, &QLineEdit::textChanged, this, &FolderFilterBar::filterTextChanged);
        connect(edit, &QLineEdit::editingFinished, this, [this]() {
            recordHistory(text());
        });
        connect(edit, &QLineEdit::returnPressed, this, [this]() {
            recordHistory(text());
        });
    }

    presetButton_->setObjectName(QStringLiteral("folderFilterPresetButton"));
    presetButton_->setText(i18n::tr("过滤预设"));
    presetButton_->setToolTip(i18n::tr("快速套用常用目录/文件忽略或包含预设"));
    presetButton_->setPopupMode(QToolButton::InstantPopup);
    presetButton_->setAutoRaise(true);

    auto* menu = new QMenu(presetButton_);
    menu->setObjectName(QStringLiteral("folderFilterPresetMenu"));
    QAction* devIgnoreAct = menu->addAction(
        i18n::tr("忽略构建与版本目录 (.git;node_modules;build;dist;__pycache__;target)"));
    connect(devIgnoreAct, &QAction::triggered, this, [this]() {
        emit excludePresetRequested(
            QStringLiteral(".git;node_modules;build;dist;__pycache__;target;out;.vs;.idea"));
    });
    QAction* tempIgnoreAct = menu->addAction(
        i18n::tr("忽略临时与中间产物 (*.tmp;*.bak;*.obj;*.pdb;*.pyc;*.log)"));
    connect(tempIgnoreAct, &QAction::triggered, this, [this]() {
        emit excludePresetRequested(
            QStringLiteral("*.tmp;*.bak;*.obj;*.pdb;*.pyc;*.log;*.swp"));
    });
    QAction* codeOnlyAct = menu->addAction(
        i18n::tr("仅比较源码与配置 (*.h;*.hpp;*.c;*.cpp;*.py;*.ts;*.js;*.json;*.qml)"));
    connect(codeOnlyAct, &QAction::triggered, this, [this]() {
        emit includePresetRequested(
            QStringLiteral("*.h;*.hpp;*.c;*.cpp;*.cc;*.py;*.ts;*.tsx;*.js;*.jsx;*.json;*.qml;*.cmake;CMakeLists.txt"));
    });
    menu->addSeparator();
    QAction* advFilterAct = menu->addAction(i18n::tr("高级过滤（大小 / 日期 / 属性）..."));
    advFilterAct->setObjectName(QStringLiteral("folderOpenAdvancedFilterAction"));
    connect(advFilterAct, &QAction::triggered, this, &FolderFilterBar::advancedFilterRequested);
    QMenu* quickSelectMenu = menu->addMenu(i18n::tr("按条件快捷选中"));
    quickSelectMenu->setObjectName(QStringLiteral("folderQuickSelectMenu"));
    QAction* selDiffAct = quickSelectMenu->addAction(i18n::tr("选中全部差异项"));
    connect(selDiffAct, &QAction::triggered, this, &FolderFilterBar::selectDifferencesRequested);
    QAction* selNewerAct = quickSelectMenu->addAction(i18n::tr("选中全部较新项"));
    connect(selNewerAct, &QAction::triggered, this, &FolderFilterBar::selectAllNewerRequested);
    QAction* selOrphanAct = quickSelectMenu->addAction(i18n::tr("选中全部仅单侧项"));
    connect(selOrphanAct, &QAction::triggered, this, &FolderFilterBar::selectAllOrphansRequested);
    menu->addSeparator();
    QAction* clearAct = menu->addAction(i18n::tr("清空包含/排除规则与快速过滤"));
    connect(clearAct, &QAction::triggered, this, [this]() {
        setText(QString());
        emit clearRulesRequested();
    });
    presetButton_->setMenu(menu);

    layout->addWidget(combo_, 1);
    layout->addWidget(presetButton_);

    loadHistory();
}

QLineEdit* FolderFilterBar::lineEdit() const
{
    return combo_ ? combo_->lineEdit() : nullptr;
}

QString FolderFilterBar::text() const
{
    return lineEdit() ? lineEdit()->text() : QString();
}

void FolderFilterBar::setText(const QString& pattern)
{
    if (QLineEdit* edit = lineEdit()) {
        edit->setText(pattern);
    }
}

void FolderFilterBar::setControlsEnabled(bool enabled)
{
    if (combo_) combo_->setEnabled(enabled);
    if (presetButton_) presetButton_->setEnabled(enabled);
}

QStringList FolderFilterBar::history() const
{
    QStringList items;
    if (!combo_) return items;
    for (int i = 0; i < combo_->count(); ++i) {
        const QString item = combo_->itemText(i).trimmed();
        if (!item.isEmpty()) items.append(item);
    }
    return items;
}

void FolderFilterBar::recordHistory(const QString& pattern)
{
    const QString trimmed = pattern.trimmed();
    if (trimmed.isEmpty() || !combo_) return;
    QStringList items = history();
    items.removeAll(trimmed);
    items.prepend(trimmed);
    while (items.size() > kMaxFilterHistory) {
        items.removeLast();
    }
    const QString current = text();
    const bool blocked = combo_->blockSignals(true);
    combo_->clear();
    combo_->addItems(items);
    if (QLineEdit* edit = combo_->lineEdit()) {
        const bool editBlocked = edit->blockSignals(true);
        edit->setText(current);
        edit->blockSignals(editBlocked);
    }
    combo_->blockSignals(blocked);
    saveHistory(items);
}

void FolderFilterBar::loadHistory()
{
    if (!combo_) return;
    const QStringList saved = settingsstore::readFilterHistory(historyKey());
    QStringList cleaned;
    for (const QString& item : saved) {
        const QString trimmed = item.trimmed();
        if (!trimmed.isEmpty() && !cleaned.contains(trimmed)) {
            cleaned.append(trimmed);
            if (cleaned.size() >= kMaxFilterHistory) break;
        }
    }
    const bool blocked = combo_->blockSignals(true);
    combo_->clear();
    combo_->addItems(cleaned);
    combo_->setCurrentIndex(-1);
    if (QLineEdit* edit = combo_->lineEdit()) {
        const bool editBlocked = edit->blockSignals(true);
        edit->clear();
        edit->blockSignals(editBlocked);
    }
    combo_->blockSignals(blocked);
}

void FolderFilterBar::saveHistory(const QStringList& entries)
{
    settingsstore::writeFilterHistory(historyKey(), entries);
}
