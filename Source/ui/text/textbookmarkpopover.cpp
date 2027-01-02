#include "textbookmarkpopover.h"
#include "textpreviewedit.h"

#include "apptheme.h"
#include "i18n.h"

#include <QApplication>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScreen>
#include <QTextBlock>
#include <QTextDocument>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString compactSnippet(const QString& raw)
{
    QString s = raw.simplified();
    if (s.size() > 42) {
        s = s.left(41) + QChar(0x2026);
    }
    return s;
}

} // namespace

TextBookmarkPopover::TextBookmarkPopover(QWidget* parent)
    : QFrame(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    setObjectName(QStringLiteral("textBookmarkPopover"));
    setProperty("unifiedGroup", true);
    setProperty("bfcThemeAware", true);
    setMinimumWidth(340);
    setMaximumWidth(460);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 8, 10, 8);
    root->setSpacing(6);

    auto* headerRow = new QHBoxLayout();
    headerRow->setContentsMargins(0, 0, 0, 0);
    headerRow->setSpacing(6);
    titleLabel_ = new QLabel(i18n::tr("文本书签"), this);
    titleLabel_->setObjectName(QStringLiteral("textBookmarkPopoverTitle"));
    titleLabel_->setProperty("role", QStringLiteral("groupHeader"));
    headerRow->addWidget(titleLabel_, 1);

    toggleCurrentButton_ = new QPushButton(i18n::tr("标记当前行"), this);
    toggleCurrentButton_->setObjectName(QStringLiteral("textBookmarkPopoverAddBtn"));
    toggleCurrentButton_->setProperty("compactAction", true);
    connect(toggleCurrentButton_, &QPushButton::clicked, this, [this]() {
        emit toggleCurrentRequested();
    });

    clearAllButton_ = new QPushButton(i18n::tr("清空"), this);
    clearAllButton_->setObjectName(QStringLiteral("textBookmarkPopoverClearBtn"));
    clearAllButton_->setProperty("compactAction", true);
    connect(clearAllButton_, &QPushButton::clicked, this, [this]() {
        emit clearAllRequested();
        hide();
    });

    headerRow->addWidget(toggleCurrentButton_);
    headerRow->addWidget(clearAllButton_);
    root->addLayout(headerRow);

    listWidget_ = new QListWidget(this);
    listWidget_->setObjectName(QStringLiteral("textBookmarkPopoverList"));
    listWidget_->setFrameShape(QFrame::NoFrame);
    listWidget_->setUniformItemSizes(true);
    listWidget_->setMinimumHeight(88);
    listWidget_->setMaximumHeight(260);
    connect(listWidget_, &QListWidget::itemActivated, this, [this](QListWidgetItem* item) {
        if (!item) return;
        const int num = item->data(Qt::UserRole).toInt();
        if (num >= 0) {
            hide();
            emit jumpRequested(num);
        }
    });
    connect(listWidget_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (!item) return;
        const int num = item->data(Qt::UserRole).toInt();
        if (num >= 0) {
            hide();
            emit jumpRequested(num);
        }
    });
    root->addWidget(listWidget_);
}

void TextBookmarkPopover::setEntries(const QVector<BookmarkEntry>& entries, bool canToggleCurrentLine)
{
    titleLabel_->setText(entries.isEmpty()
        ? i18n::tr("文本书签")
        : i18n::tr("文本书签 (%1)").arg(entries.size()));
    toggleCurrentButton_->setEnabled(canToggleCurrentLine);
    clearAllButton_->setEnabled(!entries.isEmpty());
    listWidget_->clear();

    if (entries.isEmpty()) {
        auto* empty = new QListWidgetItem(i18n::tr("暂无书签 — 按 Ctrl+F2 或点击右上角标记当前行"));
        empty->setData(Qt::UserRole, -1);
        empty->setFlags(Qt::NoItemFlags);
        listWidget_->addItem(empty);
        adjustSize();
        return;
    }

    for (const BookmarkEntry& e : entries) {
        auto* item = new QListWidgetItem(listWidget_);
        item->setData(Qt::UserRole, e.number);
        item->setSizeHint(QSize(0, 30));

        auto* rowWidget = new QWidget(listWidget_);
        auto* rowLay = new QHBoxLayout(rowWidget);
        rowLay->setContentsMargins(6, 2, 4, 2);
        rowLay->setSpacing(6);

        auto* badge = new QLabel(QStringLiteral("#%1").arg(e.number), rowWidget);
        badge->setProperty("role", QStringLiteral("keyCap"));
        auto* lineLbl = new QLabel(i18n::tr("第 %1 行").arg(e.line1Based), rowWidget);
        const QString leftPart = compactSnippet(e.leftSnippet);
        const QString rightPart = compactSnippet(e.rightSnippet);
        const QString previewText = !leftPart.isEmpty() ? leftPart : rightPart;
        auto* snippetLbl = new QLabel(previewText.isEmpty() ? i18n::tr("(空行)") : previewText, rowWidget);
        snippetLbl->setProperty("role", QStringLiteral("mutedHint"));
        snippetLbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        snippetLbl->setToolTip(e.leftSnippet.isEmpty() ? e.rightSnippet : e.leftSnippet);

        auto* rmBtn = new QToolButton(rowWidget);
        rmBtn->setObjectName(QStringLiteral("textBookmarkRemove_%1").arg(e.number));
        rmBtn->setIcon(apptheme::icon(apptheme::IconId::Close));
        rmBtn->setIconSize(QSize(11, 11));
        rmBtn->setAutoRaise(true);
        rmBtn->setToolTip(i18n::tr("移除书签 #%1").arg(e.number));
        connect(rmBtn, &QToolButton::clicked, this, [this, num = e.number]() {
            emit removeRequested(num);
        });

        rowLay->addWidget(badge);
        rowLay->addWidget(lineLbl);
        rowLay->addWidget(snippetLbl, 1);
        rowLay->addWidget(rmBtn);
        listWidget_->setItemWidget(item, rowWidget);
    }
    adjustSize();
}

void TextBookmarkPopover::showAnchoredTo(QWidget* anchor)
{
    adjustSize();
    if (anchor) {
        QPoint pos = anchor->mapToGlobal(QPoint(0, anchor->height() + 4));
        if (QScreen* screen = QGuiApplication::screenAt(pos)) {
            const QRect avail = screen->availableGeometry();
            if (pos.x() + width() > avail.right()) {
                pos.setX(qMax(avail.left(), avail.right() - width()));
            }
            if (pos.y() + height() > avail.bottom()) {
                pos.setY(qMax(avail.top(), anchor->mapToGlobal(QPoint(0, 0)).y() - height() - 4));
            }
        }
        move(pos);
    }
    show();
    raise();
    if (listWidget_) listWidget_->setFocus(Qt::PopupFocusReason);
}

int TextBookmarkPopover::entryCount() const
{
    if (!listWidget_) return 0;
    int count = 0;
    for (int i = 0; i < listWidget_->count(); ++i) {
        if (listWidget_->item(i)->data(Qt::UserRole).toInt() >= 0) {
            ++count;
        }
    }
    return count;
}

void TextBookmarkPopover::showForPage(QWidget* owner,
                                      QWidget* anchor,
                                      const QMap<int, quint64>& bookmarks,
                                      TextPreviewEdit* leftPreview,
                                      TextPreviewEdit* rightPreview,
                                      bool canToggleCurrent,
                                      const std::function<void(int)>& onJump,
                                      const std::function<void()>& onToggleCurrent,
                                      const std::function<void(int)>& onRemove,
                                      const std::function<void()>& onClearAll)
{
    if (!owner) return;
    auto* popover = owner->findChild<TextBookmarkPopover*>(QStringLiteral("textBookmarkPopover"));
    if (!popover) {
        popover = new TextBookmarkPopover(owner);
        QObject::connect(popover, &TextBookmarkPopover::jumpRequested, owner, [onJump](int n) { if (onJump) onJump(n); });
        QObject::connect(popover, &TextBookmarkPopover::toggleCurrentRequested, owner, [onToggleCurrent]() { if (onToggleCurrent) onToggleCurrent(); });
        QObject::connect(popover, &TextBookmarkPopover::removeRequested, owner, [onRemove](int n) { if (onRemove) onRemove(n); });
        QObject::connect(popover, &TextBookmarkPopover::clearAllRequested, owner, [onClearAll]() { if (onClearAll) onClearAll(); });
    }
    QVector<BookmarkEntry> entries;
    entries.reserve(bookmarks.size());
    for (auto it = bookmarks.cbegin(); it != bookmarks.cend(); ++it) {
        BookmarkEntry e;
        e.number = it.key();
        e.line1Based = it.value();
        if (leftPreview) {
            const int b = leftPreview->blockForSourceLine(e.line1Based);
            if (b >= 0) e.leftSnippet = leftPreview->document()->findBlockByNumber(b).text();
        }
        if (rightPreview) {
            const int b = rightPreview->blockForSourceLine(e.line1Based);
            if (b >= 0) e.rightSnippet = rightPreview->document()->findBlockByNumber(b).text();
        }
        entries.append(std::move(e));
    }
    std::sort(entries.begin(), entries.end(), [](const BookmarkEntry& a, const BookmarkEntry& b) {
        return a.line1Based != b.line1Based ? (a.line1Based < b.line1Based) : (a.number < b.number);
    });
    popover->setEntries(entries, canToggleCurrent);
    popover->showAnchoredTo(anchor ? anchor : owner);
}
