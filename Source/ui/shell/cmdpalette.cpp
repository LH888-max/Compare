#include "cmdpalette.h"

#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QVBoxLayout>

namespace {

QString zh(const char* value)
{
    return QString::fromUtf8(value);
}

bool isSubsequence(const QString& needle, const QString& haystack)
{
    int ni = 0;
    for (int hi = 0; hi < haystack.size() && ni < needle.size(); ++hi) {
        if (haystack.at(hi) == needle.at(ni)) ++ni;
    }
    return ni == needle.size();
}

bool matchesQuery(const CmdItem& item, const QString& needle)
{
    if (needle.isEmpty()) return true;
    const QString haystack = (item.title + QLatin1Char(' ')
                              + item.category + QLatin1Char(' ')
                              + item.keywords + QLatin1Char(' ')
                              + item.shortcut).toLower();
    const QStringList terms = needle.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString& term : terms) {
        if (!haystack.contains(term) && !(term.size() >= 2 && isSubsequence(term, haystack))) {
            return false;
        }
    }
    return true;
}

} // namespace

CmdPalette::CmdPalette(QWidget* parent)
    : QDialog(parent, Qt::Popup | Qt::FramelessWindowHint),
      searchEdit_(new QLineEdit(this)),
      listWidget_(new QListWidget(this))
{
    setObjectName(QStringLiteral("cmdPaletteDialog"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setModal(false);
    setMinimumWidth(520);
    setMaximumWidth(640);

    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);

    QVBoxLayout* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    QFrame* card = new QFrame(this);
    card->setObjectName(QStringLiteral("cmdPaletteCard"));
    card->setStyleSheet(QStringLiteral(
        "QFrame#cmdPaletteCard { background: %1; border: 1px solid %2; border-radius: 10px; }")
        .arg(tk.elevated.name(), tk.borderStrong.name()));
    QVBoxLayout* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(10, 10, 10, 10);
    cardLayout->setSpacing(6);

    QHBoxLayout* searchRow = new QHBoxLayout();
    searchRow->setContentsMargins(2, 0, 2, 0);
    searchRow->setSpacing(6);
    QLabel* iconLbl = new QLabel(card);
    iconLbl->setPixmap(apptheme::icon(apptheme::IconId::Search).pixmap(16, 16));
    searchEdit_->setObjectName(QStringLiteral("cmdPaletteSearch"));
    searchEdit_->setPlaceholderText(zh("搜索命令、新建会话或最近会话…（↑/↓ 选择，Enter 执行，Esc 关闭）"));
    searchEdit_->setClearButtonEnabled(true);
    searchEdit_->installEventFilter(this);
    searchRow->addWidget(iconLbl);
    searchRow->addWidget(searchEdit_, 1);
    cardLayout->addLayout(searchRow);

    listWidget_->setObjectName(QStringLiteral("cmdPaletteList"));
    listWidget_->setFrameShape(QFrame::NoFrame);
    listWidget_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    listWidget_->setIconSize(QSize(16, 16));
    listWidget_->setMinimumHeight(240);
    listWidget_->setMaximumHeight(340);
    listWidget_->setSelectionMode(QAbstractItemView::SingleSelection);
    cardLayout->addWidget(listWidget_, 1);

    QLabel* hint = new QLabel(zh("提示：输入「文本」「文件夹」「设置」「深色」或拼音首字母如 wb / wjj / sz 快速定位"), card);
    hint->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; padding: 0 4px;")
                        .arg(tk.textMuted.name()));
    cardLayout->addWidget(hint);

    outer->addWidget(card);

    connect(searchEdit_, &QLineEdit::textChanged, this, &CmdPalette::rebuildList);
    connect(listWidget_, &QListWidget::itemActivated, this, [this](QListWidgetItem*) {
        runCurrent();
    });
}

void CmdPalette::setItems(const QVector<CmdItem>& items)
{
    items_ = items;
    rebuildList(searchEdit_->text());
}

void CmdPalette::openCentered(QWidget* anchor)
{
    searchEdit_->clear();
    rebuildList(QString());
    adjustSize();
    if (anchor) {
        const QPoint topLeft = anchor->mapToGlobal(QPoint(0, 0));
        const int x = topLeft.x() + (anchor->width() - width()) / 2;
        const int y = topLeft.y() + qMin(92, qMax(42, anchor->height() / 7));
        move(x, y);
    }
    show();
    raise();
    activateWindow();
    searchEdit_->setFocus(Qt::PopupFocusReason);
}

bool CmdPalette::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == searchEdit_ && event->type() == QEvent::KeyPress) {
        QKeyEvent* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape) {
            reject();
            return true;
        }
        if (ke->key() == Qt::Key_Down) {
            if (listWidget_->count() > 0) {
                const int next = qMin(listWidget_->count() - 1, listWidget_->currentRow() + 1);
                listWidget_->setCurrentRow(next);
            }
            return true;
        }
        if (ke->key() == Qt::Key_Up) {
            if (listWidget_->count() > 0) {
                const int prev = qMax(0, listWidget_->currentRow() - 1);
                listWidget_->setCurrentRow(prev);
            }
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            runCurrent();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void CmdPalette::rebuildList(const QString& query)
{
    listWidget_->clear();
    visibleIndices_.clear();
    const QString needle = query.trimmed().toLower();
    for (int i = 0; i < items_.size(); ++i) {
        const CmdItem& item = items_.at(i);
        if (!matchesQuery(item, needle)) continue;
        visibleIndices_.append(i);
        QString label = item.category.isEmpty()
            ? item.title
            : QStringLiteral("[%1]  %2").arg(item.category, item.title);
        if (!item.shortcut.isEmpty()) {
            label += QStringLiteral("    (%1)").arg(item.shortcut);
        }
        QListWidgetItem* row = new QListWidgetItem(apptheme::icon(item.icon), label, listWidget_);
        row->setData(Qt::UserRole, item.id);
        row->setSizeHint(QSize(0, 30));
        listWidget_->addItem(row);
    }
    if (listWidget_->count() > 0) {
        listWidget_->setCurrentRow(0);
    }
}

void CmdPalette::runCurrent()
{
    const int row = listWidget_->currentRow();
    if (row < 0 || row >= visibleIndices_.size()) {
        reject();
        return;
    }
    const std::function<void()> fn = items_.at(visibleIndices_.at(row)).run;
    accept();
    if (fn) fn();
}
