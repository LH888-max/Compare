#include "homesessionrail.h"
#include "i18n.h"

#include "apptheme.h"
#include "sessionfoldertree.h"
#include "smoothscroll.h"
#include "workflowux.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>
#include <QVBoxLayout>

#include <functional>
#include <memory>

namespace {

inline constexpr const char* kMimeSessionIndex = "application/x-bfc-session-index";
inline constexpr const char* kMimeSessionFolder = "application/x-bfc-session-folder";

void clearLayout(QLayout* layout)
{
    if (!layout) return;
    while (std::unique_ptr<QLayoutItem> item{layout->takeAt(0)}) {
        if (QWidget* w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        if (QLayout* sub = item->layout()) {
            clearLayout(sub);
        }
    }
}

class SessionRowButton final : public QAbstractButton {
public:
    SessionRowButton(QString title,
                     QString subtitle,
                     bool selected,
                     QWidget* parent = nullptr)
        : QAbstractButton(parent),
          title_(std::move(title)),
          subtitle_(std::move(subtitle)),
          selected_(selected)
    {
        setFixedHeight(44);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_Hover, true);
        setCursor(Qt::PointingHandCursor);
        setProperty("bfcThemeAware", true);
    }

    void setSelected(bool selected)
    {
        if (selected_ == selected) return;
        selected_ = selected;
        update();
    }

    std::function<void()> onSelect;
    std::function<void()> onOpen;
    std::function<void(const QPoint&)> onContextMenu;
    int dragSessionIndex = -1;
    bool pinned = false;

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
        const bool hovered = underMouse();
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);

        QColor bg = Qt::transparent;
        if (selected_) bg = tk.accentSoft;
        else if (hovered) bg = tk.segmentedTrack;

        if (bg.alpha() > 0) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(bg);
            painter.drawRoundedRect(r, 8.0, 8.0);
        }

        if (hasFocus()) {
            painter.setPen(QPen(tk.accent, 1.0));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(r, 8.0, 8.0);
        }

        if (selected_) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(tk.accent);
            const qreal cy = rect().height() / 2.0;
            painter.drawRoundedRect(QRectF(3.0, cy - 9.0, 3.0, 18.0), 1.5, 1.5);
        }

        const QRect textArea = rect().adjusted(12, 5, -8, -5);
        QFont titleFont = font();
        titleFont.setWeight(selected_ ? QFont::DemiBold : QFont::Medium);
        painter.setFont(titleFont);
        painter.setPen(selected_ ? tk.accentText : tk.textPrimary);
        const QFontMetrics titleFm(titleFont);
        const int topH = titleFm.height();
        int titleLeft = textArea.left();
        if (pinned) {
            constexpr int kStarSz = 12;
            const int starY = textArea.top() + (topH - kStarSz) / 2;
            const QPixmap starPm = apptheme::renderIcon(
                QStringLiteral("star"),
                QSize(kStarSz, kStarSz),
                selected_ ? tk.accentText : tk.accent,
                devicePixelRatioF());
            painter.drawPixmap(titleLeft, starY, starPm);
            titleLeft += kStarSz + 4;
        }
        const int titleWidth = qMax(0, textArea.right() - titleLeft + 1);
        const QString elidedTitle = workflowux::elidePathMiddle(title_, titleFm, titleWidth);
        painter.drawText(QRect(titleLeft, textArea.top(), titleWidth, topH),
                         Qt::AlignLeft | Qt::AlignVCenter, elidedTitle);

        QFont subFont = font();
        if (subFont.pointSizeF() > 1.0) {
            subFont.setPointSizeF(qMax(8.0, subFont.pointSizeF() - 1.0));
        }
        painter.setFont(subFont);
        painter.setPen(tk.textMuted);
        const QFontMetrics subFm(subFont);
        const QString elidedSub = subFm.elidedText(subtitle_, Qt::ElideRight, textArea.width());
        painter.drawText(QRect(textArea.left(), textArea.top() + topH + 1,
                               textArea.width(), textArea.height() - topH - 1),
                         Qt::AlignLeft | Qt::AlignVCenter, elidedSub);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event && event->button() == Qt::LeftButton) {
            dragStartPos_ = event->pos();
            setFocus(Qt::MouseFocusReason);
            if (onSelect) onSelect();
        }
        QAbstractButton::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (event && (event->buttons() & Qt::LeftButton) && dragSessionIndex >= 0
            && (event->pos() - dragStartPos_).manhattanLength() >= QApplication::startDragDistance()) {
            QWidget* dragOwner = window() ? window() : static_cast<QWidget*>(this);
            auto* drag = new QDrag(dragOwner);
            auto* mime = new QMimeData();
            mime->setData(QString::fromLatin1(kMimeSessionIndex), QByteArray::number(dragSessionIndex));
            drag->setMimeData(mime);
            drag->exec(Qt::MoveAction);
            return;
        }
        QAbstractButton::mouseMoveEvent(event);
    }

    void contextMenuEvent(QContextMenuEvent* event) override
    {
        if (event && onContextMenu) {
            if (onSelect) onSelect();
            onContextMenu(event->globalPos());
            event->accept();
            return;
        }
        QAbstractButton::contextMenuEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        if (event && event->button() == Qt::LeftButton) {
            if (onSelect) onSelect();
            if (onOpen) onOpen();
            event->accept();
            return;
        }
        QAbstractButton::mouseDoubleClickEvent(event);
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (event && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
            if (onSelect) onSelect();
            if (onOpen) onOpen();
            event->accept();
            return;
        }
        if (event && event->key() == Qt::Key_Space) {
            if (onSelect) onSelect();
            event->accept();
            return;
        }
        QAbstractButton::keyPressEvent(event);
    }

private:
    QString title_;
    QString subtitle_;
    bool selected_ = false;
    QPoint dragStartPos_;
};

class SessionFolderRowWidget final : public QWidget {
public:
    SessionFolderRowWidget(QString folderPath, bool isDefault, QWidget* parent = nullptr)
        : QWidget(parent),
          folderPath_(std::move(folderPath)),
          isDefault_(isDefault)
    {
        setAcceptDrops(true);
        setProperty("bfcThemeAware", true);
    }

    std::function<void(int, const QString&)> onSessionDropped;
    std::function<void(const QString&, const QString&)> onFolderDropped;
    std::function<void(const QPoint&)> onContextMenu;

protected:
    void paintEvent(QPaintEvent* event) override
    {
        QWidget::paintEvent(event);
        if (!dropActive_) return;
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
        const QRectF r = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
        painter.setBrush(tk.accentSoft);
        painter.setPen(QPen(tk.accent, 1.5));
        painter.drawRoundedRect(r, 6.0, 6.0);
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event && event->button() == Qt::LeftButton) {
            dragStartPos_ = event->pos();
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (event && (event->buttons() & Qt::LeftButton) && !isDefault_ && !folderPath_.isEmpty()
            && (event->pos() - dragStartPos_).manhattanLength() >= QApplication::startDragDistance()) {
            QWidget* dragOwner = window() ? window() : static_cast<QWidget*>(this);
            auto* drag = new QDrag(dragOwner);
            auto* mime = new QMimeData();
            mime->setData(QString::fromLatin1(kMimeSessionFolder), folderPath_.toUtf8());
            drag->setMimeData(mime);
            drag->exec(Qt::MoveAction);
            return;
        }
        QWidget::mouseMoveEvent(event);
    }

    void dragEnterEvent(QDragEnterEvent* event) override
    {
        if (canAcceptMime(event ? event->mimeData() : nullptr)) {
            dropActive_ = true;
            update();
            event->acceptProposedAction();
            return;
        }
        event->ignore();
    }

    void dragMoveEvent(QDragMoveEvent* event) override
    {
        if (canAcceptMime(event ? event->mimeData() : nullptr)) {
            event->acceptProposedAction();
            return;
        }
        event->ignore();
    }

    void dragLeaveEvent(QDragLeaveEvent* event) override
    {
        Q_UNUSED(event);
        if (dropActive_) {
            dropActive_ = false;
            update();
        }
    }

    void dropEvent(QDropEvent* event) override
    {
        dropActive_ = false;
        update();
        const QMimeData* mime = event ? event->mimeData() : nullptr;
        if (!canAcceptMime(mime)) {
            if (event) event->ignore();
            return;
        }
        const QString targetPath = isDefault_ ? QString() : folderPath_;
        if (mime->hasFormat(QString::fromLatin1(kMimeSessionIndex))) {
            bool ok = false;
            const int srcIdx = QString::fromUtf8(mime->data(QString::fromLatin1(kMimeSessionIndex))).toInt(&ok);
            if (ok && srcIdx >= 0 && onSessionDropped) {
                onSessionDropped(srcIdx, targetPath);
                event->acceptProposedAction();
                return;
            }
        } else if (mime->hasFormat(QString::fromLatin1(kMimeSessionFolder))) {
            const QString srcFolder = QString::fromUtf8(mime->data(QString::fromLatin1(kMimeSessionFolder)));
            if (!srcFolder.isEmpty() && onFolderDropped) {
                onFolderDropped(srcFolder, targetPath);
                event->acceptProposedAction();
                return;
            }
        }
        event->ignore();
    }

    void contextMenuEvent(QContextMenuEvent* event) override
    {
        if (event && onContextMenu) {
            onContextMenu(event->globalPos());
            event->accept();
            return;
        }
        QWidget::contextMenuEvent(event);
    }

private:
    bool canAcceptMime(const QMimeData* mime) const
    {
        if (!mime) return false;
        if (mime->hasFormat(QString::fromLatin1(kMimeSessionIndex))) {
            return true;
        }
        if (mime->hasFormat(QString::fromLatin1(kMimeSessionFolder))) {
            const QString srcFolder = QString::fromUtf8(mime->data(QString::fromLatin1(kMimeSessionFolder)));
            if (srcFolder.isEmpty()) return false;
            const QString target = isDefault_ ? QString() : folderPath_;
            if (target.isEmpty()) {
                return !sessionfoldertree::parentFolderPath(srcFolder).isEmpty();
            }
            return !sessionfoldertree::isSameOrDescendant(target, srcFolder);
        }
        return false;
    }

    QString folderPath_;
    bool isDefault_ = false;
    bool dropActive_ = false;
    QPoint dragStartPos_;
};

} // namespace

HomeSessionRail::HomeSessionRail(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("homeSessionRail"));
    setProperty("homeRail", true);
    setProperty("bfcThemeAware", true);
    setMinimumWidth(232);
    setMaximumWidth(272);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 12, 12, 10);
    root->setSpacing(8);

    searchEdit_ = new QLineEdit(this);
    searchEdit_->setObjectName(QStringLiteral("homeSessionSearch"));
    searchEdit_->setProperty("homeSearchField", true);
    searchEdit_->setPlaceholderText(i18n::tr("搜索会话或路径..."));
    searchEdit_->setMinimumHeight(30);
    searchEdit_->setClearButtonEnabled(false);
    searchEdit_->setAccessibleName(i18n::tr("搜索会话"));
    searchIconAction_ = searchEdit_->addAction(QIcon(), QLineEdit::LeadingPosition);
    searchEdit_->installEventFilter(this);
    connect(searchEdit_, &QLineEdit::textEdited, this, &HomeSessionRail::searchTextEdited);
    root->addWidget(searchEdit_);

    scrollArea_ = new QScrollArea(this);
    scrollArea_->setFrameShape(QFrame::NoFrame);
    scrollArea_->setWidgetResizable(true);
    scrollArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea_->setFocusPolicy(Qt::NoFocus);
    scrollArea_->setProperty("homeRailScroll", true);
    smoothscroll::install(scrollArea_);

    auto* scrollContent = new QWidget(scrollArea_);
    scrollContent->setProperty("homeRailScrollContent", true);
    auto* scrollLayout = new QVBoxLayout(scrollContent);
    scrollLayout->setContentsMargins(0, 2, 0, 4);
    scrollLayout->setSpacing(6);

    auto* autoHeading = new QLabel(i18n::tr("自动保存"), scrollContent);
    autoHeading->setProperty("homeRailSection", true);
    scrollLayout->addWidget(autoHeading);

    autoEmptyLabel_ = new QLabel(i18n::tr("打开比较后会自动记录在这里"), scrollContent);
    autoEmptyLabel_->setObjectName(QStringLiteral("homeAutoSavedSessionsEmpty"));
    autoEmptyLabel_->setProperty("role", QStringLiteral("mutedHint"));
    autoEmptyLabel_->setWordWrap(true);
    autoEmptyLabel_->setContentsMargins(8, 0, 4, 0);
    scrollLayout->addWidget(autoEmptyLabel_);

    autoListWidget_ = new QWidget(scrollContent);
    autoListWidget_->setObjectName(QStringLiteral("homeAutoSavedSessionsList"));
    autoListLayout_ = new QVBoxLayout(autoListWidget_);
    autoListLayout_->setContentsMargins(0, 0, 0, 0);
    autoListLayout_->setSpacing(2);
    scrollLayout->addWidget(autoListWidget_);

    auto* sepMid = new QFrame(scrollContent);
    sepMid->setProperty("homeHairline", true);
    sepMid->setFixedHeight(1);
    scrollLayout->addWidget(sepMid);

    auto* savedHeading = new QLabel(i18n::tr("保存的会话"), scrollContent);
    savedHeading->setProperty("homeRailSection", true);
    scrollLayout->addWidget(savedHeading);

    auto* savedHeaderRow = new QHBoxLayout();
    savedHeaderRow->setContentsMargins(6, 0, 4, 2);
    savedHeaderRow->setSpacing(4);

    newFolderBtn_ = new QPushButton(i18n::tr("+ 分组"), scrollContent);
    newFolderBtn_->setObjectName(QStringLiteral("homeNewSessionFolderButton"));
    newFolderBtn_->setProperty("homeRailPill", true);
    newFolderBtn_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    newFolderBtn_->setToolTip(i18n::tr("新建会话分组目录（支持多级与规则继承）"));
    connect(newFolderBtn_, &QPushButton::clicked, this, [this]() {
        emit createFolderRequested(QString());
    });
    savedHeaderRow->addWidget(newFolderBtn_);

    pinBtn_ = new QPushButton(i18n::tr("置顶"), scrollContent);
    pinBtn_->setObjectName(QStringLiteral("homeSessionPinButton"));
    pinBtn_->setProperty("homeRailPill", true);
    pinBtn_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    pinBtn_->setVisible(false);
    connect(pinBtn_, &QPushButton::clicked, this, [this]() {
        if (selectedSavedSourceIndex_ >= 0) {
            emit pinSessionRequested(selectedSavedSourceIndex_);
        }
    });
    savedHeaderRow->addWidget(pinBtn_);

    folderBtn_ = new QPushButton(i18n::tr("分组"), scrollContent);
    folderBtn_->setObjectName(QStringLiteral("homeSessionFolderButton"));
    folderBtn_->setProperty("homeRailPill", true);
    folderBtn_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    folderBtn_->setVisible(false);
    connect(folderBtn_, &QPushButton::clicked, this, [this]() {
        if (selectedSavedSourceIndex_ >= 0) {
            emit assignFolderRequested(selectedSavedSourceIndex_);
        }
    });
    savedHeaderRow->addWidget(folderBtn_);
    savedHeaderRow->addStretch(1);
    scrollLayout->addLayout(savedHeaderRow);

    folderFilterBar_ = new QWidget(scrollContent);
    folderFilterBar_->setObjectName(QStringLiteral("homeSessionFolderFilterBar"));
    folderFilterBar_->setVisible(false);
    auto* filterLayout = new QVBoxLayout(folderFilterBar_);
    filterLayout->setContentsMargins(6, 0, 4, 0);
    filterLayout->setSpacing(4);
    scrollLayout->addWidget(folderFilterBar_);

    savedEmptyLabel_ = new QLabel(i18n::tr("在对比页按 Ctrl+S 保存常用组合"), scrollContent);
    savedEmptyLabel_->setObjectName(QStringLiteral("homeSavedSessionsEmpty"));
    savedEmptyLabel_->setProperty("role", QStringLiteral("mutedHint"));
    savedEmptyLabel_->setWordWrap(true);
    savedEmptyLabel_->setContentsMargins(8, 0, 4, 0);
    scrollLayout->addWidget(savedEmptyLabel_);

    savedListWidget_ = new QWidget(scrollContent);
    savedListWidget_->setObjectName(QStringLiteral("homeSavedSessionsList"));
    savedListLayout_ = new QVBoxLayout(savedListWidget_);
    savedListLayout_->setContentsMargins(0, 0, 0, 0);
    savedListLayout_->setSpacing(2);
    scrollLayout->addWidget(savedListWidget_);

    scrollLayout->addStretch(1);
    scrollArea_->setWidget(scrollContent);
    root->addWidget(scrollArea_, 1);

    auto* sepBottom = new QFrame(this);
    sepBottom->setProperty("homeHairline", true);
    sepBottom->setFixedHeight(1);
    root->addWidget(sepBottom);

    auto* footerRow = new QHBoxLayout();
    footerRow->setContentsMargins(0, 0, 0, 0);
    footerRow->setSpacing(2);

    auto makeFooterBtn = [this, footerRow](const QString& id, const QString& label) -> QPushButton* {
        auto* btn = new QPushButton(label, this);
        btn->setObjectName(QStringLiteral("nav_") + id);
        btn->setProperty("homeRailFooter", true);
        btn->setMinimumHeight(28);
        btn->setFocusPolicy(Qt::StrongFocus);
        btn->setAccessibleName(label);
        btn->setIconSize(QSize(13, 13));
        connect(btn, &QPushButton::clicked, this, [this, id]() { emit utilityActivated(id); });
        footerRow->addWidget(btn);
        return btn;
    };
    settingsBtn_ = makeFooterBtn(QStringLiteral("settings"), i18n::tr("设置"));
    helpBtn_ = makeFooterBtn(QStringLiteral("help"), i18n::tr("帮助"));
    aboutBtn_ = makeFooterBtn(QStringLiteral("about"), i18n::tr("关于"));
    root->addLayout(footerRow);

    applyTheme();
}

void HomeSessionRail::setSearchText(const QString& text)
{
    if (searchEdit_ && searchEdit_->text() != text) {
        searchEdit_->setText(text);
    }
}

void HomeSessionRail::focusSearch()
{
    if (!searchEdit_) return;
    searchEdit_->setFocus(Qt::ShortcutFocusReason);
    searchEdit_->selectAll();
}

bool HomeSessionRail::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == searchEdit_ && event && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape && !searchEdit_->text().isEmpty()) {
            searchEdit_->clear();
            emit searchTextEdited(QString());
            return true;
        }
        if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) {
            emit openSelectedRequested();
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}

void HomeSessionRail::updateData(const QStringList& savedFolders,
                                 const QString& selectedFolderFilter,
                                 const QVariantList& filteredAutoSessions,
                                 const QVariantList& filteredSavedSessions,
                                 const QList<HomeSessionTreeRow>& treeRows,
                                 int totalAutoCount,
                                 int totalSavedCount,
                                 const QString& selectedGroup,
                                 int selectedIndex,
                                 const QVariantMap& selectedEntry,
                                 bool hasSelection)
{
    const bool savedSelected = (selectedGroup == QLatin1String("saved") && hasSelection);
    selectedSavedSourceIndex_ = savedSelected
        ? selectedEntry.value(QStringLiteral("sourceIndex")).toInt()
        : -1;
    pinBtn_->setVisible(savedSelected);
    folderBtn_->setVisible(savedSelected);
    if (savedSelected) {
        pinBtn_->setText(selectedEntry.value(QStringLiteral("pinned")).toBool()
                             ? i18n::tr("取消置顶")
                             : i18n::tr("置顶"));
    }

    autoEmptyLabel_->setVisible(filteredAutoSessions.isEmpty());
    autoEmptyLabel_->setText(totalAutoCount > 0
                                 ? i18n::tr("没有匹配的自动保存会话")
                                 : i18n::tr("尚无自动保存会话"));
    autoListWidget_->setVisible(!filteredAutoSessions.isEmpty());
    rebuildAutoList(filteredAutoSessions, selectedGroup, selectedIndex);

    rebuildFolderFilterBar(savedFolders, selectedFolderFilter);

    savedEmptyLabel_->setVisible(filteredSavedSessions.isEmpty() && treeRows.isEmpty());
    savedEmptyLabel_->setText(totalSavedCount > 0
                                  ? i18n::tr("没有匹配的保存会话")
                                  : i18n::tr("尚无保存的会话"));
    savedListWidget_->setVisible(!filteredSavedSessions.isEmpty() || !treeRows.isEmpty());
    rebuildSavedTree(treeRows, filteredSavedSessions, selectedGroup, selectedEntry, hasSelection);
}

void HomeSessionRail::rebuildFolderFilterBar(const QStringList& savedFolders,
                                             const QString& selectedFilter)
{
    const bool showBar = savedFolders.size() > 1;
    const int availW = qMax(188, (folderFilterBar_->width() > 60 ? folderFilterBar_->width() : 232) - 4);
    const QString sig = showBar
        ? (QString::number(availW) + QLatin1Char('|') + selectedFilter + QLatin1Char('|') + savedFolders.join(QLatin1Char('\x1f')))
        : QStringLiteral("__hidden__");
    if (sig == lastFolderFilterSignature_) {
        return;
    }
    lastFolderFilterSignature_ = sig;
    clearLayout(folderFilterBar_->layout());
    folderFilterBar_->setVisible(showBar);
    if (!showBar) return;

    auto* vbox = qobject_cast<QVBoxLayout*>(folderFilterBar_->layout());
    auto* currentRow = new QHBoxLayout();
    currentRow->setContentsMargins(0, 0, 0, 0);
    currentRow->setSpacing(4);
    vbox->addLayout(currentRow);
    int rowWidth = 0;

    auto addPill = [&](const QString& label, const QString& filterValue) {
        auto* btn = new QPushButton(folderFilterBar_);
        btn->setProperty("homeRailFilterPill", true);
        btn->setCheckable(true);
        btn->setChecked(selectedFilter == filterValue);
        btn->setToolTip(label);
        const QFontMetrics fm(btn->font());
        const int maxTextW = qMax(60, availW - 22);
        const QString display = workflowux::elidePathMiddle(label, fm, maxTextW);
        btn->setText(display);
        const int pillW = qMin(availW, fm.horizontalAdvance(display) + 20);
        btn->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
        if (rowWidth > 0 && rowWidth + 4 + pillW > availW) {
            currentRow->addStretch(1);
            currentRow = new QHBoxLayout();
            currentRow->setContentsMargins(0, 0, 0, 0);
            currentRow->setSpacing(4);
            vbox->addLayout(currentRow);
            rowWidth = 0;
        }
        connect(btn, &QPushButton::clicked, this, [this, filterValue]() {
            emit folderFilterSelected(filterValue);
        });
        currentRow->addWidget(btn);
        rowWidth += (rowWidth > 0 ? 4 : 0) + pillW;
    };

    addPill(i18n::tr("全部"), QString());
    for (const QString& folder : savedFolders) {
        const QString label = (folder == QLatin1String(i18n::kDefaultSessionFolderToken))
            ? i18n::tr("默认") : folder;
        addPill(label, folder);
    }
    currentRow->addStretch(1);
}

void HomeSessionRail::rebuildAutoList(const QVariantList& items,
                                      const QString& selectedGroup,
                                      int selectedIndex)
{
    QString sig;
    sig.reserve(items.size() * 48);
    for (int i = 0; i < items.size(); ++i) {
        const QVariantMap entry = items.at(i).toMap();
        sig += entry.value(QStringLiteral("title")).toString();
        sig += QLatin1Char('\x1f');
        sig += entry.value(QStringLiteral("type")).toString();
        sig += QLatin1Char('\x1f');
        sig += entry.value(QStringLiteral("subtitle")).toString();
        sig += QLatin1Char('\x1f');
        sig += QString::number(entry.value(QStringLiteral("sourceIndex")).toInt());
        sig += QLatin1Char('\x1e');
    }
    if (sig == lastAutoSignature_ && autoListLayout_->count() == items.size()) {
        for (int i = 0; i < autoListLayout_->count(); ++i) {
            if (auto* btn = dynamic_cast<SessionRowButton*>(autoListLayout_->itemAt(i)->widget())) {
                btn->setSelected(selectedGroup == QLatin1String("auto") && selectedIndex == i);
            }
        }
        return;
    }
    lastAutoSignature_ = sig;
    clearLayout(autoListLayout_);
    for (int i = 0; i < items.size(); ++i) {
        const QVariantMap entry = items.at(i).toMap();
        const bool isSel = (selectedGroup == QLatin1String("auto") && selectedIndex == i);
        const QString title = entry.value(QStringLiteral("title")).toString();
        QString sub = entry.value(QStringLiteral("type")).toString();
        if (sub.isEmpty()) sub = entry.value(QStringLiteral("subtitle")).toString();
        if (sub.isEmpty()) sub = i18n::tr("最近会话");

        auto* rowBtn = new SessionRowButton(title, sub, isSel, autoListWidget_);
        rowBtn->setObjectName(QStringLiteral("homeAutoSavedSession_") + QString::number(i));
        rowBtn->setAccessibleName(i18n::tr("选择自动保存会话 ") + title);
        rowBtn->setToolTip(entry.value(QStringLiteral("subtitle")).toString());
        const int sourceIndex = entry.value(QStringLiteral("sourceIndex")).toInt();
        rowBtn->onSelect = [this, i]() { emit sessionSelected(QStringLiteral("auto"), i); };
        rowBtn->onOpen = [this, sourceIndex]() {
            emit sessionOpened(QStringLiteral("auto"), sourceIndex);
        };
        autoListLayout_->addWidget(rowBtn);
    }
}

void HomeSessionRail::rebuildSavedTree(const QList<HomeSessionTreeRow>& rows,
                                       const QVariantList& filteredSavedSessions,
                                       const QString& selectedGroup,
                                       const QVariantMap& selectedEntry,
                                       bool hasSelection)
{
    const int selectedSource = (selectedGroup == QLatin1String("saved") && hasSelection)
        ? selectedEntry.value(QStringLiteral("sourceIndex")).toInt()
        : -1;
    QString sig;
    sig.reserve(rows.size() * 64);
    for (const HomeSessionTreeRow& row : rows) {
        sig += row.kind + QLatin1Char('|') + row.label + QLatin1Char('|') + row.name
            + QLatin1Char('|') + row.path + QLatin1Char('|') + QString::number(row.depth)
            + QLatin1Char('|') + QString::number(row.count)
            + QLatin1Char('|') + QString::number(row.ownRuleCount)
            + QLatin1Char('|') + QString::number(row.effectiveRuleCount)
            + QLatin1Char('|') + (row.expanded ? QLatin1Char('1') : QLatin1Char('0'))
            + QLatin1Char('|') + QString::number(row.flatIndex)
            + QLatin1Char('|') + row.entry.value(QStringLiteral("title")).toString()
            + QLatin1Char('|') + QString::number(row.entry.value(QStringLiteral("sourceIndex")).toInt())
            + QLatin1Char('|') + (row.entry.value(QStringLiteral("pinned")).toBool() ? QLatin1Char('P') : QLatin1Char('-'))
            + QLatin1Char('|') + (row.entry.value(QStringLiteral("locked")).toBool() ? QLatin1Char('L') : QLatin1Char('-'))
            + QLatin1Char('|') + (row.entry.value(QStringLiteral("inheritFolderRules"), true).toBool() ? QLatin1Char('I') : QLatin1Char('-'))
            + QLatin1Char('|') + QString::number(row.entry.value(QStringLiteral("inheritedRuleCount")).toInt())
            + QLatin1Char('\x1e');
    }
    if (sig == lastSavedSignature_ && savedListLayout_->count() == rows.size()) {
        for (int i = 0; i < savedListLayout_->count(); ++i) {
            if (QWidget* w = savedListLayout_->itemAt(i)->widget()) {
                for (QAbstractButton* ab : w->findChildren<QAbstractButton*>()) {
                    if (auto* btn = dynamic_cast<SessionRowButton*>(ab)) {
                        const int src = btn->property("homeSavedSourceIndex").toInt();
                        btn->setSelected(selectedGroup == QLatin1String("saved")
                                         && hasSelection && src == selectedSource);
                    }
                }
            }
        }
        return;
    }
    lastSavedSignature_ = sig;
    clearLayout(savedListLayout_);
    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());

    for (const HomeSessionTreeRow& row : rows) {
        if (row.kind == QLatin1String("section")) {
            auto* secLabel = new QLabel(
                QStringLiteral("%1 (%2)").arg(row.label).arg(row.count), savedListWidget_);
            secLabel->setProperty("homePinnedSection", true);
            secLabel->setContentsMargins(8, 2, 0, 2);
            savedListLayout_->addWidget(secLabel);
            continue;
        }
        if (row.kind == QLatin1String("folder")) {
            const bool isDefaultFolder = (row.path == QLatin1String(i18n::kDefaultSessionFolderToken));
            auto* folderHost = new SessionFolderRowWidget(row.path, isDefaultFolder, savedListWidget_);
            folderHost->setObjectName(QStringLiteral("homeSessionFolderRow_") + row.path);
            auto* hbox = new QHBoxLayout(folderHost);
            hbox->setContentsMargins(row.depth * 12, 0, 0, 0);
            hbox->setSpacing(2);

            auto* toggleBtn = new QPushButton(
                QStringLiteral("%1 (%2)").arg(row.name).arg(row.count), folderHost);
            toggleBtn->setObjectName(QStringLiteral("homeSessionFolderNode_") + row.path);
            toggleBtn->setProperty("homeFolderNode", true);
            toggleBtn->setProperty("homeFolderExpanded", row.expanded);
            toggleBtn->setIcon(apptheme::icon(
                row.expanded ? apptheme::IconId::ChevronDown : apptheme::IconId::ChevronRight,
                tk.textMuted));
            toggleBtn->setIconSize(QSize(11, 11));
            toggleBtn->setMinimumHeight(26);
            const QString folderPath = row.path;
            if (!isDefaultFolder) {
                toggleBtn->setToolTip(row.effectiveRuleCount > 0
                                          ? i18n::tr("分组 %1（已生效 %2 项继承规则；支持拖放会话/子分组至此，右键管理）")
                                                .arg(folderPath)
                                                .arg(row.effectiveRuleCount)
                                          : i18n::tr("分组 %1（支持拖放会话/子分组至此，右键新建子分组或配置继承规则）")
                                                .arg(folderPath));
            }
            connect(toggleBtn, &QPushButton::clicked, this, [this, folderPath]() {
                emit folderExpandedToggled(folderPath);
            });
            hbox->addWidget(toggleBtn, 1);

            if (!isDefaultFolder) {
                auto* ruleBtn = new QPushButton(
                    row.ownRuleCount > 0
                        ? i18n::tr("规则·%1").arg(row.ownRuleCount)
                        : (row.effectiveRuleCount > 0 ? i18n::tr("继承·%1").arg(row.effectiveRuleCount) : i18n::tr("规则")),
                    folderHost);
                ruleBtn->setObjectName(QStringLiteral("homeSessionFolderRules_") + row.path);
                ruleBtn->setProperty("homeRailPill", true);
                ruleBtn->setToolTip(i18n::tr("配置此分组的过滤与比较继承规则"));
                connect(ruleBtn, &QPushButton::clicked, this, [this, folderPath]() {
                    emit editFolderRulesRequested(folderPath);
                });
                hbox->addWidget(ruleBtn, 0);
            }

            auto* openBtn = new QPushButton(i18n::tr("打开"), folderHost);
            openBtn->setObjectName(QStringLiteral("homeSessionFolderOpen_") + row.path);
            openBtn->setProperty("homeRailPill", true);
            openBtn->setToolTip(i18n::tr("批量打开此分组（含子分组）下的全部会话"));
            openBtn->setEnabled(row.count > 0);
            connect(openBtn, &QPushButton::clicked, this, [this, folderPath]() {
                emit folderBatchOpenRequested(folderPath);
            });
            hbox->addWidget(openBtn, 0);

            folderHost->onSessionDropped = [this](int srcIndex, const QString& dstFolder) {
                QMetaObject::invokeMethod(
                    this,
                    [this, srcIndex, dstFolder]() { emit sessionDroppedOnFolder(srcIndex, dstFolder); },
                    Qt::QueuedConnection);
            };
            folderHost->onFolderDropped = [this](const QString& srcFolder, const QString& dstFolder) {
                QMetaObject::invokeMethod(
                    this,
                    [this, srcFolder, dstFolder]() { emit folderDroppedOnFolder(srcFolder, dstFolder); },
                    Qt::QueuedConnection);
            };
            folderHost->onContextMenu = [this, folderPath, isDefaultFolder, cnt = row.count](const QPoint& globalPos) {
                QMenu menu(this);
                if (!isDefaultFolder) {
                    connect(menu.addAction(i18n::tr("新建子分组…")), &QAction::triggered, this, [this, folderPath]() {
                        emit createFolderRequested(folderPath);
                    });
                    connect(menu.addAction(i18n::tr("分组规则与继承…")), &QAction::triggered, this, [this, folderPath]() {
                        emit editFolderRulesRequested(folderPath);
                    });
                    connect(menu.addAction(i18n::tr("重命名或移动分组…")), &QAction::triggered, this, [this, folderPath]() {
                        emit renameFolderRequested(folderPath);
                    });
                    menu.addSeparator();
                } else {
                    connect(menu.addAction(i18n::tr("新建分组…")), &QAction::triggered, this, [this]() {
                        emit createFolderRequested(QString());
                    });
                }
                QAction* batchOpen = menu.addAction(i18n::tr("批量打开全部分组会话"));
                batchOpen->setEnabled(cnt > 0);
                connect(batchOpen, &QAction::triggered, this, [this, folderPath]() {
                    emit folderBatchOpenRequested(folderPath);
                });
                if (!isDefaultFolder) {
                    menu.addSeparator();
                    connect(menu.addAction(i18n::tr("删除分组")), &QAction::triggered, this, [this, folderPath]() {
                        emit deleteFolderRequested(folderPath);
                    });
                }
                menu.exec(globalPos);
            };

            savedListLayout_->addWidget(folderHost);
            continue;
        }
        if (row.kind == QLatin1String("session")) {
            const QVariantMap& entry = row.entry;
            const int sourceIndex = entry.value(QStringLiteral("sourceIndex")).toInt();
            const bool isSel = (selectedGroup == QLatin1String("saved")
                                && hasSelection && sourceIndex == selectedSource);
            const bool available = entry.value(QStringLiteral("available")).toBool();
            const bool pinned = entry.value(QStringLiteral("pinned")).toBool();
            const bool locked = entry.value(QStringLiteral("locked")).toBool();
            const bool inheritRules = entry.value(QStringLiteral("inheritFolderRules"), true).toBool();
            const int inhCount = entry.value(QStringLiteral("inheritedRuleCount")).toInt(0);
            const QString rawTitle = entry.value(QStringLiteral("title")).toString();
            const QString displayTitle = (locked ? i18n::tr("[锁定] ") : QString()) + rawTitle;
            QString sub = entry.value(QStringLiteral("type")).toString();
            if (sub.isEmpty()) sub = i18n::tr("保存的会话");
            if (inhCount > 0) {
                sub += i18n::tr(" · 继承 %1 项规则").arg(inhCount);
            }

            int filteredIdx = 0;
            for (int k = 0; k < filteredSavedSessions.size(); ++k) {
                if (filteredSavedSessions.at(k).toMap().value(QStringLiteral("sourceIndex")).toInt()
                    == sourceIndex) {
                    filteredIdx = k;
                    break;
                }
            }

            auto* holder = new QWidget(savedListWidget_);
            auto* hbox = new QHBoxLayout(holder);
            hbox->setContentsMargins(row.depth * 12, 0, 0, 0);
            hbox->setSpacing(0);

            auto* btn = new SessionRowButton(displayTitle, sub, isSel, holder);
            btn->dragSessionIndex = sourceIndex;
            btn->pinned = pinned;
            btn->setObjectName(QStringLiteral("homeSavedSession_") + QString::number(row.flatIndex));
            btn->setProperty("homeSavedSourceIndex", sourceIndex);
            btn->setAccessibleName(i18n::tr("选择保存的会话 ") + rawTitle);
            const QString folder = entry.value(QStringLiteral("folder")).toString();
            const QString path = entry.value(QStringLiteral("path")).toString();
            btn->setToolTip(!folder.isEmpty() ? (folder + QString::fromUtf8(" · ") + path) : path);
            btn->onSelect = [this, filteredIdx]() {
                emit sessionSelected(QStringLiteral("saved"), filteredIdx);
            };
            btn->onOpen = [this, available, sourceIndex]() {
                if (available) emit sessionOpened(QStringLiteral("saved"), sourceIndex);
            };
            btn->onContextMenu = [this, available, sourceIndex, pinned, locked, inheritRules](const QPoint& globalPos) {
                QMenu menu(this);
                QAction* openAct = menu.addAction(i18n::tr("打开会话"));
                openAct->setEnabled(available);
                connect(openAct, &QAction::triggered, this, [this, sourceIndex]() {
                    emit sessionOpened(QStringLiteral("saved"), sourceIndex);
                });
                connect(menu.addAction(pinned ? i18n::tr("取消置顶") : i18n::tr("置顶会话")),
                        &QAction::triggered, this, [this, sourceIndex]() {
                            emit pinSessionRequested(sourceIndex);
                        });
                connect(menu.addAction(i18n::tr("移动到分组…")),
                        &QAction::triggered, this, [this, sourceIndex]() {
                            emit assignFolderRequested(sourceIndex);
                        });
                QAction* inhAct = menu.addAction(i18n::tr("继承父分组过滤/比较规则"));
                inhAct->setCheckable(true);
                inhAct->setChecked(inheritRules);
                inhAct->setEnabled(available && !locked);
                connect(inhAct, &QAction::toggled, this, [this, sourceIndex](bool checked) {
                    emit sessionInheritRulesToggled(sourceIndex, checked);
                });
                menu.exec(globalPos);
            };
            hbox->addWidget(btn);
            savedListLayout_->addWidget(holder);
        }
    }
}

void HomeSessionRail::refreshUtilityIcons()
{
    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
    if (searchIconAction_) {
        searchIconAction_->setIcon(apptheme::icon(apptheme::IconId::Search, tk.textMuted));
    }
    if (settingsBtn_) {
        settingsBtn_->setIcon(apptheme::icon(apptheme::IconId::Settings, tk.textMuted));
    }
    if (helpBtn_) {
        helpBtn_->setIcon(apptheme::icon(apptheme::IconId::Help, tk.textMuted));
    }
    if (aboutBtn_) {
        aboutBtn_->setIcon(apptheme::icon(apptheme::IconId::Info, tk.textMuted));
    }
}

void HomeSessionRail::applyTheme()
{
    refreshUtilityIcons();
    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
    if (savedListWidget_) {
        for (QPushButton* btn : savedListWidget_->findChildren<QPushButton*>()) {
            if (btn->property("homeFolderNode").toBool()) {
                const bool expanded = btn->property("homeFolderExpanded").toBool();
                btn->setIcon(apptheme::icon(
                    expanded ? apptheme::IconId::ChevronDown : apptheme::IconId::ChevronRight,
                    tk.textMuted));
            }
        }
    }
    update();
}
