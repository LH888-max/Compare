#include "textimportancerulespanel.h"

#include "i18n.h"
#include "sessionrulesdialog.h"
#include "smoothscroll.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QDialog>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QTableView>
#include <QVBoxLayout>

#include <algorithm>

namespace {

void configureRuleTable(QTableView* view)
{
    view->setAlternatingRowColors(true);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->setSelectionMode(QAbstractItemView::ExtendedSelection);
    view->setEditTriggers(QAbstractItemView::DoubleClicked
                          | QAbstractItemView::EditKeyPressed
                          | QAbstractItemView::SelectedClicked);
    view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    view->verticalHeader()->setVisible(false);
    view->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    view->verticalHeader()->setDefaultSectionSize(26);
    view->horizontalHeader()->setHighlightSections(false);
    view->setMinimumHeight(88);
    view->setMaximumHeight(136);
    smoothscroll::install(view);
}

QWidget* makeRow(const QList<QWidget*>& widgets)
{
    auto* w = new QWidget;
    auto* lay = new QHBoxLayout(w);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(10);
    for (QWidget* item : widgets) {
        if (item) lay->addWidget(item);
    }
    lay->addStretch(1);
    return w;
}

} // namespace

TextImportanceRulesPanel::TextImportanceRulesPanel(const BackingControls& backing, QWidget* parent)
    : QWidget(parent),
      backing_(backing)
{
    setObjectName(QStringLiteral("textImportanceRulesPanel"));
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(10);

    if (backing_.ignoreRegexBacking) {
        backing_.ignoreRegexBacking->setParent(this);
        backing_.ignoreRegexBacking->hide();
    }
    if (backing_.replacementBacking) {
        backing_.replacementBacking->setParent(this);
        backing_.replacementBacking->hide();
    }

    // Card 1: Optional BC5 Grammar Importance Checklist
    const bool hasGrammar = backing_.ignoreComments || backing_.ignoreStrings || backing_.ignoreNumbers
        || backing_.ignoreIdentifiers || backing_.ignorePreprocessor || backing_.orphansImportant;
    if (hasGrammar) {
        QList<QWidget*> rows;
        if (backing_.ignoreComments || backing_.ignoreStrings || backing_.ignoreNumbers) {
            rows.append(makeRow({backing_.ignoreComments, backing_.ignoreStrings, backing_.ignoreNumbers}));
        }
        if (backing_.ignoreIdentifiers || backing_.ignorePreprocessor) {
            rows.append(makeRow({backing_.ignoreIdentifiers, backing_.ignorePreprocessor}));
        }
        if (backing_.orphansImportant) {
            rows.append(makeRow({backing_.orphansImportant}));
        }
        root->addWidget(SessionRulesDialog::createGroupCard(
            i18n::tr("语法元素重要度（勾选表示忽略此类次要差异）"), rows, this));
    }

    // Card 2: Visual Unimportant Text Patterns Table
    if (backing_.ignoreRegexBacking) {
        auto* ignoreBox = new QWidget(this);
        auto* ignoreLay = new QVBoxLayout(ignoreBox);
        ignoreLay->setContentsMargins(0, 0, 0, 0);
        ignoreLay->setSpacing(6);

        ignoreModel_ = new QStandardItemModel(0, 2, this);
        ignoreModel_->setHorizontalHeaderLabels({i18n::tr("启用"), i18n::tr("不重要文本（支持普通文本或正则表达式）")});
        ignoreTable_ = new QTableView(ignoreBox);
        ignoreTable_->setObjectName(QStringLiteral("textUnimportantRulesTable"));
        ignoreTable_->setModel(ignoreModel_);
        configureRuleTable(ignoreTable_);
        ignoreTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        ignoreTable_->setColumnWidth(0, 52);
        ignoreTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        ignoreLay->addWidget(ignoreTable_);

        auto* ignoreBtns = new QHBoxLayout;
        ignoreBtns->setContentsMargins(0, 0, 0, 0);
        ignoreBtns->setSpacing(6);
        addIgnoreBtn_ = new QPushButton(i18n::tr("添加规则"), ignoreBox);
        addIgnoreBtn_->setObjectName(QStringLiteral("textAddUnimportantRuleButton"));
        addIgnoreBtn_->setProperty("compactAction", true);
        removeIgnoreBtn_ = new QPushButton(i18n::tr("删除选中"), ignoreBox);
        removeIgnoreBtn_->setObjectName(QStringLiteral("textRemoveUnimportantRuleButton"));
        removeIgnoreBtn_->setProperty("compactAction", true);
        ignoreBtns->addWidget(addIgnoreBtn_);
        ignoreBtns->addWidget(removeIgnoreBtn_);
        if (backing_.presetsButton) {
            backing_.presetsButton->setParent(ignoreBox);
            backing_.presetsButton->setText(i18n::tr("常用预设..."));
            ignoreBtns->addWidget(backing_.presetsButton);
        }
        ignoreBtns->addStretch(1);
        ignoreLay->addLayout(ignoreBtns);

        root->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("不重要文本列表"), {ignoreBox}, this));

        connect(addIgnoreBtn_, &QPushButton::clicked, this, [this]() {
            addIgnoreRow(QString(), true, true);
        });
        connect(removeIgnoreBtn_, &QPushButton::clicked, this, &TextImportanceRulesPanel::removeSelectedIgnoreRows);
        connect(ignoreModel_, &QStandardItemModel::itemChanged, this, [this](QStandardItem*) {
            flushIgnoreToBacking();
        });
        connect(backing_.ignoreRegexBacking, &QLineEdit::textChanged, this, [this]() {
            if (!syncingIgnore_) loadIgnoreFromBacking();
        });
        backing_.ignoreRegexBacking->installEventFilter(this);
        setControlsEnabled(backing_.ignoreRegexBacking->isEnabled());
        loadIgnoreFromBacking();
    }

    // Card 3: Visual Find -> Replace Table
    if (backing_.replacementBacking) {
        auto* replaceBox = new QWidget(this);
        auto* replaceLay = new QVBoxLayout(replaceBox);
        replaceLay->setContentsMargins(0, 0, 0, 0);
        replaceLay->setSpacing(6);

        replaceModel_ = new QStandardItemModel(0, 3, this);
        replaceModel_->setHorizontalHeaderLabels({i18n::tr("启用"), i18n::tr("查找文本"), i18n::tr("替换为")});
        replaceTable_ = new QTableView(replaceBox);
        replaceTable_->setObjectName(QStringLiteral("textReplacementsTable"));
        replaceTable_->setModel(replaceModel_);
        configureRuleTable(replaceTable_);
        replaceTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
        replaceTable_->setColumnWidth(0, 52);
        replaceTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        replaceTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        replaceLay->addWidget(replaceTable_);

        auto* repBtns = new QHBoxLayout;
        repBtns->setContentsMargins(0, 0, 0, 0);
        repBtns->setSpacing(6);
        addReplaceBtn_ = new QPushButton(i18n::tr("添加替换"), replaceBox);
        addReplaceBtn_->setObjectName(QStringLiteral("textAddReplacementButton"));
        addReplaceBtn_->setProperty("compactAction", true);
        removeReplaceBtn_ = new QPushButton(i18n::tr("删除选中"), replaceBox);
        removeReplaceBtn_->setObjectName(QStringLiteral("textRemoveReplacementButton"));
        removeReplaceBtn_->setProperty("compactAction", true);
        auto* repHint = new QLabel(i18n::tr("将左侧与右侧的对应内容视为等价（例如旧版本号视为新版本号）"), replaceBox);
        repHint->setProperty("role", QStringLiteral("mutedHint"));
        repBtns->addWidget(addReplaceBtn_);
        repBtns->addWidget(removeReplaceBtn_);
        repBtns->addSpacing(6);
        repBtns->addWidget(repHint, 1);
        replaceLay->addLayout(repBtns);

        root->addWidget(SessionRulesDialog::createGroupCard(i18n::tr("等价文本替换"), {replaceBox}, this));

        connect(addReplaceBtn_, &QPushButton::clicked, this, [this]() {
            addReplacementRow(QString(), QString(), true, true);
        });
        connect(removeReplaceBtn_, &QPushButton::clicked, this, &TextImportanceRulesPanel::removeSelectedReplacementRows);
        connect(replaceModel_, &QStandardItemModel::itemChanged, this, [this](QStandardItem*) {
            flushReplacementsToBacking();
        });
        connect(backing_.replacementBacking, &QLineEdit::textChanged, this, [this]() {
            if (!syncingReplace_) loadReplacementsFromBacking();
        });
        loadReplacementsFromBacking();
    }

    for (QWidget* p = parent; p; p = p->parentWidget()) {
        if (auto* parentDlg = qobject_cast<QDialog*>(p)) {
            connect(parentDlg, &QDialog::rejected, this, [this]() {
                loadIgnoreFromBacking();
                loadReplacementsFromBacking();
            });
            break;
        }
    }
}

bool TextImportanceRulesPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == backing_.ignoreRegexBacking && event && event->type() == QEvent::EnabledChange) {
        setControlsEnabled(backing_.ignoreRegexBacking->isEnabled());
    }
    return QWidget::eventFilter(watched, event);
}

void TextImportanceRulesPanel::setControlsEnabled(bool enabled)
{
    if (ignoreTable_) ignoreTable_->setEnabled(enabled);
    if (addIgnoreBtn_) addIgnoreBtn_->setEnabled(enabled);
    if (removeIgnoreBtn_) removeIgnoreBtn_->setEnabled(enabled);
    if (replaceTable_) replaceTable_->setEnabled(enabled);
    if (addReplaceBtn_) addReplaceBtn_->setEnabled(enabled);
    if (removeReplaceBtn_) removeReplaceBtn_->setEnabled(enabled);
}

void TextImportanceRulesPanel::addIgnoreRow(const QString& pattern, bool checked, bool beginEdit)
{
    if (!ignoreModel_) return;
    const bool prevSync = syncingIgnore_;
    syncingIgnore_ = true;
    auto* chk = new QStandardItem();
    chk->setCheckable(true);
    chk->setEditable(false);
    chk->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    auto* pat = new QStandardItem(pattern);
    pat->setEditable(true);
    const int row = ignoreModel_->rowCount();
    ignoreModel_->appendRow({chk, pat});
    syncingIgnore_ = prevSync;
    if (beginEdit && ignoreTable_) {
        const QModelIndex idx = ignoreModel_->index(row, 1);
        ignoreTable_->setCurrentIndex(idx);
        ignoreTable_->edit(idx);
    }
}

void TextImportanceRulesPanel::removeSelectedIgnoreRows()
{
    if (!ignoreTable_ || !ignoreTable_->selectionModel()) return;
    QModelIndexList rows = ignoreTable_->selectionModel()->selectedRows();
    if (rows.isEmpty()) return;
    std::sort(rows.begin(), rows.end(), [](const QModelIndex& a, const QModelIndex& b) {
        return a.row() > b.row();
    });
    syncingIgnore_ = true;
    for (const QModelIndex& idx : std::as_const(rows)) {
        ignoreModel_->removeRow(idx.row());
    }
    syncingIgnore_ = false;
    flushIgnoreToBacking();
}

void TextImportanceRulesPanel::loadIgnoreFromBacking()
{
    if (!backing_.ignoreRegexBacking || !ignoreModel_) return;
    syncingIgnore_ = true;
    ignoreModel_->removeRows(0, ignoreModel_->rowCount());
    const QStringList parts = backing_.ignoreRegexBacking->text().split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& raw : parts) {
        const QString trimmed = raw.trimmed();
        if (!trimmed.isEmpty()) {
            addIgnoreRow(trimmed, true, false);
        }
    }
    syncingIgnore_ = false;
}

void TextImportanceRulesPanel::flushIgnoreToBacking()
{
    if (syncingIgnore_ || !backing_.ignoreRegexBacking || !ignoreModel_) return;
    QStringList active;
    for (int r = 0; r < ignoreModel_->rowCount(); ++r) {
        const QStandardItem* chk = ignoreModel_->item(r, 0);
        const QStandardItem* pat = ignoreModel_->item(r, 1);
        if (!chk || !pat || chk->checkState() != Qt::Checked) continue;
        const QString p = pat->text().trimmed();
        if (!p.isEmpty()) active.append(p);
    }
    syncingIgnore_ = true;
    backing_.ignoreRegexBacking->setText(active.join(QStringLiteral("; ")));
    syncingIgnore_ = false;
}

void TextImportanceRulesPanel::addReplacementRow(const QString& findText,
                                                 const QString& replaceText,
                                                 bool checked,
                                                 bool beginEdit)
{
    if (!replaceModel_) return;
    const bool prevSync = syncingReplace_;
    syncingReplace_ = true;
    auto* chk = new QStandardItem();
    chk->setCheckable(true);
    chk->setEditable(false);
    chk->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    auto* fromItem = new QStandardItem(findText);
    fromItem->setEditable(true);
    auto* toItem = new QStandardItem(replaceText);
    toItem->setEditable(true);
    const int row = replaceModel_->rowCount();
    replaceModel_->appendRow({chk, fromItem, toItem});
    syncingReplace_ = prevSync;
    if (beginEdit && replaceTable_) {
        const QModelIndex idx = replaceModel_->index(row, 1);
        replaceTable_->setCurrentIndex(idx);
        replaceTable_->edit(idx);
    }
}

void TextImportanceRulesPanel::removeSelectedReplacementRows()
{
    if (!replaceTable_ || !replaceTable_->selectionModel()) return;
    QModelIndexList rows = replaceTable_->selectionModel()->selectedRows();
    if (rows.isEmpty()) return;
    std::sort(rows.begin(), rows.end(), [](const QModelIndex& a, const QModelIndex& b) {
        return a.row() > b.row();
    });
    syncingReplace_ = true;
    for (const QModelIndex& idx : std::as_const(rows)) {
        replaceModel_->removeRow(idx.row());
    }
    syncingReplace_ = false;
    flushReplacementsToBacking();
}

void TextImportanceRulesPanel::loadReplacementsFromBacking()
{
    if (!backing_.replacementBacking || !replaceModel_) return;
    syncingReplace_ = true;
    replaceModel_->removeRows(0, replaceModel_->rowCount());
    const QStringList parts = backing_.replacementBacking->text().split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& raw : parts) {
        const QString trimmed = raw.trimmed();
        if (trimmed.isEmpty()) continue;
        const int arrow = trimmed.indexOf(QStringLiteral("=>"));
        if (arrow > 0) {
            addReplacementRow(trimmed.left(arrow).trimmed(), trimmed.mid(arrow + 2).trimmed(), true, false);
        } else {
            addReplacementRow(trimmed, QString(), true, false);
        }
    }
    syncingReplace_ = false;
}

void TextImportanceRulesPanel::flushReplacementsToBacking()
{
    if (syncingReplace_ || !backing_.replacementBacking || !replaceModel_) return;
    QStringList active;
    for (int r = 0; r < replaceModel_->rowCount(); ++r) {
        const QStandardItem* chk = replaceModel_->item(r, 0);
        const QStandardItem* fromItem = replaceModel_->item(r, 1);
        const QStandardItem* toItem = replaceModel_->item(r, 2);
        if (!chk || !fromItem || !toItem || chk->checkState() != Qt::Checked) continue;
        const QString f = fromItem->text().trimmed();
        const QString t = toItem->text().trimmed();
        if (!f.isEmpty()) {
            active.append(f + QStringLiteral("=>") + t);
        }
    }
    syncingReplace_ = true;
    backing_.replacementBacking->setText(active.join(QStringLiteral("; ")));
    syncingReplace_ = false;
}
