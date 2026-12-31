#include "helpdialog.h"

#include "apptheme.h"
#include "diagnosticreport.h"
#include "i18n.h"
#include "preferencesbus.h"
#include "printbus.h"
#include "smoothscroll.h"
#include "workflowux.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QEvent>
#include <QFileDialog>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QGuiApplication>
#include <QHelpEvent>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QSizePolicy>
#include <QSortFilterProxyModel>
#include <QSplitter>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>
#include <QToolTip>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>

namespace {

constexpr int kTopicIdRole = Qt::UserRole + 1;
constexpr int kSearchCorpusRole = Qt::UserRole + 2;
constexpr int kIconIdRole = Qt::UserRole + 3;
constexpr int kMaxHistoryEntries = 64;

class HelpNavItemDelegate final : public QStyledItemDelegate {
public:
    explicit HelpNavItemDelegate(QObject* parent = nullptr)
        : QStyledItemDelegate(parent)
    {
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        const bool selected = (opt.state & QStyle::State_Selected) != 0;
        const bool active = ((opt.state & QStyle::State_Active) != 0)
            && opt.widget && opt.widget->hasFocus();
        const bool hovered = (opt.state & QStyle::State_MouseOver) != 0;
        const bool dark = apptheme::isDark();
        const apptheme::Tokens tk = apptheme::tokens(dark);

        if (painter) {
            QColor pillBg;
            if (selected && active) {
                pillBg = tk.accentFill;
            } else if (selected) {
                pillBg = apptheme::blendOver(
                    QColor(tk.textPrimary.red(), tk.textPrimary.green(), tk.textPrimary.blue(), dark ? 36 : 26),
                    tk.sidebar);
            } else if (hovered) {
                pillBg = tk.hoverSurface;
            }
            if (pillBg.isValid()) {
                painter->save();
                painter->setRenderHint(QPainter::Antialiasing, true);
                painter->setPen(Qt::NoPen);
                painter->setBrush(pillBg);
                painter->drawRoundedRect(QRectF(opt.rect).adjusted(0.0, 1.0, 0.0, -1.0), 7.0, 7.0);
                painter->restore();
            }
        }

        if (selected && active) {
            opt.palette.setColor(QPalette::Text, Qt::white);
            opt.palette.setColor(QPalette::HighlightedText, Qt::white);
            opt.font.setWeight(QFont::DemiBold);
        } else if (selected) {
            opt.palette.setColor(QPalette::Text, tk.textPrimary);
            opt.palette.setColor(QPalette::HighlightedText, tk.textPrimary);
            opt.font.setWeight(QFont::DemiBold);
        } else {
            opt.palette.setColor(QPalette::Text, tk.textPrimary);
        }
        opt.state &= ~(QStyle::State_Selected | QStyle::State_MouseOver | QStyle::State_HasFocus);
        const QStyle* st = opt.widget ? opt.widget->style() : QApplication::style();
        st->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);
    }

protected:
    void initStyleOption(QStyleOptionViewItem* option, const QModelIndex& index) const override
    {
        QStyledItemDelegate::initStyleOption(option, index);
        if (!option) {
            return;
        }
        const QVariant iconVar = index.data(kIconIdRole);
        if (!iconVar.isValid()) {
            return;
        }
        const auto iconId = static_cast<apptheme::IconId>(iconVar.toInt());
        const bool selected = (option->state & QStyle::State_Selected) != 0;
        const bool active = ((option->state & QStyle::State_Active) != 0)
            && option->widget && option->widget->hasFocus();
        const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
        if (selected && active) {
            option->icon = apptheme::icon(iconId, Qt::white);
        } else if (selected) {
            option->icon = apptheme::icon(iconId, tk.textPrimary);
        } else {
            // Neutral quiet gray for unselected tree icons so navigation titles lead visually.
            option->icon = apptheme::icon(iconId, tk.textMuted);
        }
    }

    bool helpEvent(QHelpEvent* event,
                   QAbstractItemView* view,
                   const QStyleOptionViewItem& option,
                   const QModelIndex& index) override
    {
        if (event && event->type() == QEvent::ToolTip && view && index.isValid()) {
            const QString text = index.data(Qt::DisplayRole).toString();
            if (!text.isEmpty()) {
                QStyleOptionViewItem opt = option;
                initStyleOption(&opt, index);
                const QStyle* st = view->style();
                const QRect textRect = st
                    ? st->subElementRect(QStyle::SE_ItemViewItemText, &opt, view)
                    : opt.rect;
                const int avail = qMax(0, textRect.width() - 4);
                if (opt.fontMetrics.horizontalAdvance(text) > avail) {
                    workflowux::showPlainToolTip(event->globalPos(), text, view, opt.rect);
                    return true;
                }
            }
            QToolTip::hideText();
            return true;
        }
        return QStyledItemDelegate::helpEvent(event, view, option, index);
    }
};

QPointer<HelpDialog>& globalHelpInstance()
{
    static QPointer<HelpDialog> instance;
    return instance;
}

class TopicFilterProxyModel final : public QSortFilterProxyModel {
public:
    explicit TopicFilterProxyModel(QObject* parent = nullptr)
        : QSortFilterProxyModel(parent)
    {
        setRecursiveFilteringEnabled(true);
    }

    void setQuery(const QString& query)
    {
        const QString trimmed = query.trimmed();
        if (query_ == trimmed) {
            return;
        }
        query_ = trimmed;
        invalidateFilter();
    }

    int visibleTopicCount() const
    {
        int count = 0;
        const int volRows = rowCount();
        for (int v = 0; v < volRows; ++v) {
            const QModelIndex volIdx = index(v, 0);
            count += rowCount(volIdx);
        }
        return count;
    }

    QModelIndex findTopicProxyIndex(const QString& topicId) const
    {
        const int volRows = rowCount();
        for (int v = 0; v < volRows; ++v) {
            const QModelIndex volIdx = index(v, 0);
            const int topicRows = rowCount(volIdx);
            for (int t = 0; t < topicRows; ++t) {
                const QModelIndex topicIdx = index(t, 0, volIdx);
                if (topicIdx.data(kTopicIdRole).toString() == topicId) {
                    return topicIdx;
                }
            }
        }
        return {};
    }

    QModelIndex firstVisibleTopicIndex() const
    {
        const int volRows = rowCount();
        for (int v = 0; v < volRows; ++v) {
            const QModelIndex volIdx = index(v, 0);
            if (rowCount(volIdx) > 0) {
                return index(0, 0, volIdx);
            }
        }
        return {};
    }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override
    {
        if (query_.isEmpty()) {
            return true;
        }
        const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
        const QString topicId = idx.data(kTopicIdRole).toString();
        if (topicId.isEmpty()) {
            return false; // Volume rows are retained automatically by recursive filtering.
        }
        const QString corpus = idx.data(kSearchCorpusRole).toString();
        return corpus.contains(query_, Qt::CaseInsensitive);
    }

private:
    QString query_;
};

QToolButton* makeNavToolButton(const QString& objectName,
                               apptheme::IconId iconId,
                               const QString& text,
                               const QString& tooltip,
                               QWidget* parent)
{
    auto* btn = new QToolButton(parent);
    btn->setObjectName(objectName);
    btn->setIcon(apptheme::icon(iconId));
    btn->setIconSize(QSize(15, 15));
    btn->setText(text);
    btn->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    btn->setAutoRaise(true);
    btn->setToolTip(tooltip);
    btn->setAccessibleName(tooltip);
    return btn;
}

} // namespace

HelpDialog::HelpDialog(Page page, QWidget* parent)
    : QDialog(parent,
              Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint
                  | Qt::WindowMinimizeButtonHint | Qt::WindowMaximizeButtonHint
                  | Qt::WindowCloseButtonHint)
{
    initUi(topicIdForPage(page));
}

HelpDialog::HelpDialog(const QString& topicId, QWidget* parent)
    : QDialog(parent,
              Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint
                  | Qt::WindowMinimizeButtonHint | Qt::WindowMaximizeButtonHint
                  | Qt::WindowCloseButtonHint)
{
    initUi(topicId);
}

void HelpDialog::initUi(const QString& initialTopicId)
{
    volumes_ = helpcontent::volumes();
    topics_ = helpcontent::topics();

    setObjectName(QStringLiteral("helpDialog"));
    setProperty("bfcThemeAware", true);
    setWindowTitle(i18n::tr("帮助中心"));
    setModal(false);
    setWindowModality(Qt::NonModal);
    resize(1040, 680);
    setMinimumSize(760, 480);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_QuitOnClose, false);

    // Top Navigation Bar: frameless Apple toolbar with grouped Back/Forward + Home / Zoom / Find / Print
    auto* topBar = new QWidget(this);
    topBar->setObjectName(QStringLiteral("helpTopBar"));
    auto* topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(12, 7, 12, 7);
    topLayout->setSpacing(6);

    auto* historyGroup = new QFrame(topBar);
    historyGroup->setObjectName(QStringLiteral("helpHistoryGroup"));
    historyGroup->setProperty("navButtonGroup", true);
    auto* historyLayout = new QHBoxLayout(historyGroup);
    historyLayout->setContentsMargins(2, 2, 2, 2);
    historyLayout->setSpacing(0);

    backButton_ = makeNavToolButton(
        QStringLiteral("helpBackButton"), apptheme::IconId::CopyLeft,
        QString(), i18n::tr("返回上一浏览主题 (Alt+Left)"), historyGroup);
    auto* historySep = new QFrame(historyGroup);
    historySep->setFrameShape(QFrame::VLine);
    historySep->setFrameShadow(QFrame::Plain);
    historySep->setFixedHeight(14);
    forwardButton_ = makeNavToolButton(
        QStringLiteral("helpForwardButton"), apptheme::IconId::CopyRight,
        QString(), i18n::tr("前往下一浏览主题 (Alt+Right)"), historyGroup);
    historyLayout->addWidget(backButton_);
    historyLayout->addWidget(historySep);
    historyLayout->addWidget(forwardButton_);

    homeButton_ = makeNavToolButton(
        QStringLiteral("helpHomeButton"), apptheme::IconId::Home,
        i18n::tr("主页"), i18n::tr("回到快速上手首页"), topBar);

    zoomResetButton_ = new QToolButton(topBar);
    zoomResetButton_->setObjectName(QStringLiteral("helpZoomResetButton"));
    zoomResetButton_->setAutoRaise(true);
    zoomResetButton_->setText(QStringLiteral("100%"));
    zoomResetButton_->setToolTip(i18n::tr("重置正文缩放 (Ctrl+0 · 支持 Ctrl+滚轮缩放)"));
    zoomResetButton_->setAccessibleName(i18n::tr("重置正文缩放"));
    zoomResetButton_->hide();

    findButton_ = makeNavToolButton(
        QStringLiteral("helpFindButton"), apptheme::IconId::Search,
        i18n::tr("页内查找"), i18n::tr("在当前帮助页内查找文字 (Ctrl+F)"), topBar);

    printButton_ = makeNavToolButton(
        QStringLiteral("helpPrintButton"), apptheme::IconId::File,
        i18n::tr("打印 / PDF"), i18n::tr("打印当前帮助主题或导出为 PDF (Ctrl+P)"), topBar);

    topLayout->addWidget(historyGroup);
    topLayout->addWidget(homeButton_);
    topLayout->addStretch(1);
    topLayout->addWidget(zoomResetButton_);
    topLayout->addWidget(findButton_);
    topLayout->addWidget(printButton_);

    auto* topDivider = new QFrame(this);
    topDivider->setFrameShape(QFrame::HLine);
    topDivider->setFrameShadow(QFrame::Plain);

    // Left Sidebar: Search + Hierarchical Volume/Topic Tree
    auto* sidebar = new QWidget(this);
    sidebar->setObjectName(QStringLiteral("helpSidebar"));
    sidebar->setMinimumWidth(240);

    searchEdit_ = new QLineEdit(sidebar);
    searchEdit_->setObjectName(QStringLiteral("helpSearchEdit"));
    searchEdit_->setPlaceholderText(i18n::tr("搜索目录或帮助正文..."));
    searchEdit_->setClearButtonEnabled(true);

    searchHintLabel_ = new QLabel(sidebar);
    searchHintLabel_->setObjectName(QStringLiteral("helpSearchHint"));
    searchHintLabel_->setProperty("secondaryText", true);
    searchHintLabel_->setWordWrap(true);
    searchHintLabel_->hide();

    navModel_ = new QStandardItemModel(this);
    navProxy_ = new TopicFilterProxyModel(this);
    navProxy_->setSourceModel(navModel_);

    navView_ = new QTreeView(sidebar);
    navView_->setObjectName(QStringLiteral("helpNav"));
    navView_->setModel(navProxy_);
    navView_->setItemDelegate(new HelpNavItemDelegate(navView_));
    navView_->setHeaderHidden(true);
    navView_->setFrameShape(QFrame::NoFrame);
    navView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    navView_->setSelectionMode(QAbstractItemView::SingleSelection);
    navView_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    navView_->setUniformRowHeights(true);
    navView_->setAnimated(true);
    navView_->setIndentation(16);
    navView_->setIconSize(QSize(15, 15));
    navView_->setTextElideMode(Qt::ElideRight);
    smoothscroll::install(navView_);

    auto* sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(10, 10, 10, 10);
    sidebarLayout->setSpacing(8);
    sidebarLayout->addWidget(searchEdit_);
    sidebarLayout->addWidget(searchHintLabel_);
    sidebarLayout->addWidget(navView_, 1);

    // Right Content Host: Collapsible In-Page Find Bar + Content Browser
    auto* contentHost = new QWidget(this);
    contentHost->setObjectName(QStringLiteral("helpContentHost"));
    auto* contentLayout = new QVBoxLayout(contentHost);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);

    findBar_ = new QWidget(contentHost);
    findBar_->setObjectName(QStringLiteral("helpFindBar"));
    auto* findLayout = new QHBoxLayout(findBar_);
    findLayout->setContentsMargins(14, 6, 12, 6);
    findLayout->setSpacing(6);

    findEdit_ = new QLineEdit(findBar_);
    findEdit_->setObjectName(QStringLiteral("helpFindEdit"));
    findEdit_->setPlaceholderText(i18n::tr("在当前主题中查找..."));
    findEdit_->setClearButtonEnabled(true);
    findEdit_->setMinimumWidth(220);
    findEdit_->installEventFilter(this);

    findCountLabel_ = new QLabel(findBar_);
    findCountLabel_->setObjectName(QStringLiteral("helpFindCountLabel"));
    findCountLabel_->setProperty("role", QStringLiteral("mutedHint"));
    findCountLabel_->setMinimumWidth(46);
    findCountLabel_->setAlignment(Qt::AlignCenter);

    findPrevButton_ = makeNavToolButton(
        QStringLiteral("helpFindPrevButton"), apptheme::IconId::PrevDiff,
        QString(), i18n::tr("上一处匹配 (Shift+Enter)"), findBar_);
    findNextButton_ = makeNavToolButton(
        QStringLiteral("helpFindNextButton"), apptheme::IconId::NextDiff,
        QString(), i18n::tr("下一处匹配 (Enter)"), findBar_);
    findCloseButton_ = makeNavToolButton(
        QStringLiteral("helpFindCloseButton"), apptheme::IconId::Cancel,
        QString(), i18n::tr("关闭页内查找 (Esc)"), findBar_);

    findLayout->addWidget(findEdit_, 1);
    findLayout->addWidget(findCountLabel_);
    findLayout->addWidget(findPrevButton_);
    findLayout->addWidget(findNextButton_);
    findLayout->addWidget(findCloseButton_);
    findBar_->hide();

    browser_ = new QTextBrowser(contentHost);
    browser_->setObjectName(QStringLiteral("helpContentBrowser"));
    browser_->setFrameShape(QFrame::NoFrame);
    browser_->document()->setDocumentMargin(26);
    browser_->setOpenLinks(false);
    browser_->setOpenExternalLinks(false);
    browser_->viewport()->installEventFilter(this);
    smoothscroll::install(browser_);

    contentLayout->addWidget(findBar_);
    contentLayout->addWidget(browser_, 1);

    splitter_ = new QSplitter(Qt::Horizontal, this);
    splitter_->setObjectName(QStringLiteral("helpSplitter"));
    splitter_->setChildrenCollapsible(false);
    splitter_->addWidget(sidebar);
    splitter_->addWidget(contentHost);
    splitter_->setStretchFactor(0, 0);
    splitter_->setStretchFactor(1, 1);
    splitter_->setSizes({300, 740});

    buildNavigationTree();

    auto* bottomDivider = new QFrame(this);
    bottomDivider->setFrameShape(QFrame::HLine);
    bottomDivider->setFrameShadow(QFrame::Plain);

    auto* copyButton = new QPushButton(i18n::tr("复制软件信息"), this);
    copyButton->setObjectName(QStringLiteral("copySoftwareInformationButton"));
    auto* diagnosticButton = new QPushButton(i18n::tr("保存诊断报告..."), this);
    diagnosticButton->setObjectName(QStringLiteral("saveDiagnosticReportButton"));
    auto* closeButton = new QPushButton(i18n::tr("关闭"), this);
    closeButton->setObjectName(QStringLiteral("helpCloseButton"));
    closeButton->setProperty("primaryAction", true);
    closeButton->setDefault(true);

    auto* buttons = new QHBoxLayout;
    buttons->setContentsMargins(16, 10, 16, 12);
    buttons->setSpacing(8);
    buttons->addWidget(copyButton);
    buttons->addWidget(diagnosticButton);
    buttons->addStretch();
    buttons->addWidget(closeButton);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(topBar);
    layout->addWidget(topDivider);
    layout->addWidget(splitter_, 1);
    layout->addWidget(bottomDivider);
    layout->addLayout(buttons);

    connect(backButton_, &QToolButton::clicked, this, &HelpDialog::goBack);
    connect(forwardButton_, &QToolButton::clicked, this, &HelpDialog::goForward);
    connect(homeButton_, &QToolButton::clicked, this, &HelpDialog::goHome);
    connect(zoomResetButton_, &QToolButton::clicked, this, &HelpDialog::resetZoom);
    connect(findButton_, &QToolButton::clicked, this, &HelpDialog::openFindBar);
    connect(printButton_, &QToolButton::clicked, this, &HelpDialog::printCurrentTopic);
    connect(searchEdit_, &QLineEdit::textChanged, this, &HelpDialog::onSearchTextChanged);
    connect(findEdit_, &QLineEdit::textChanged, this, &HelpDialog::onFindTextChanged);
    connect(findPrevButton_, &QToolButton::clicked, this, &HelpDialog::findPrevious);
    connect(findNextButton_, &QToolButton::clicked, this, &HelpDialog::findNext);
    connect(findCloseButton_, &QToolButton::clicked, this, &HelpDialog::closeFindBar);
    connect(navView_->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &HelpDialog::onNavCurrentChanged);
    connect(browser_, &QTextBrowser::anchorClicked, this, &HelpDialog::onAnchorClicked);
    connect(copyButton, &QPushButton::clicked, this, &HelpDialog::copySoftwareInformation);
    connect(diagnosticButton, &QPushButton::clicked, this, &HelpDialog::saveDiagnosticReport);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::close);

    auto* backShortcut = new QShortcut(QKeySequence(Qt::ALT | Qt::Key_Left), this);
    connect(backShortcut, &QShortcut::activated, this, &HelpDialog::goBack);
    auto* fwdShortcut = new QShortcut(QKeySequence(Qt::ALT | Qt::Key_Right), this);
    connect(fwdShortcut, &QShortcut::activated, this, &HelpDialog::goForward);
    auto* printShortcut = new QShortcut(QKeySequence::Print, this);
    connect(printShortcut, &QShortcut::activated, this, &HelpDialog::printCurrentTopic);
    auto* findShortcut = new QShortcut(QKeySequence::Find, this);
    connect(findShortcut, &QShortcut::activated, this, &HelpDialog::openFindBar);
    auto* findNextShortcut = new QShortcut(QKeySequence::FindNext, this);
    connect(findNextShortcut, &QShortcut::activated, this, &HelpDialog::findNext);
    auto* findPrevShortcut = new QShortcut(QKeySequence::FindPrevious, this);
    connect(findPrevShortcut, &QShortcut::activated, this, &HelpDialog::findPrevious);
    auto* zoomInShortcut = new QShortcut(QKeySequence::ZoomIn, this);
    connect(zoomInShortcut, &QShortcut::activated, this, &HelpDialog::zoomInContent);
    auto* zoomOutShortcut = new QShortcut(QKeySequence::ZoomOut, this);
    connect(zoomOutShortcut, &QShortcut::activated, this, &HelpDialog::zoomOutContent);
    auto* zoomResetShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_0), this);
    connect(zoomResetShortcut, &QShortcut::activated, this, &HelpDialog::resetZoom);

    connect(&PreferencesBus::instance(), &PreferencesBus::themeChanged, this, [this]() {
        refreshContent(true);
        apptheme::applyWindowFrame(this, apptheme::isDark());
    });
    connect(&PreferencesBus::instance(), &PreferencesBus::paletteChanged, this, [this]() {
        refreshContent(true);
    });

    lastRenderedDark_ = apptheme::isDark();
    navigateToTopic(initialTopicId, QString(), true);
}

void HelpDialog::buildNavigationTree()
{
    navModel_->clear();
    QFont volumeFont = navView_->font();
    volumeFont.setBold(true);

    for (const helpcontent::Volume& vol : std::as_const(volumes_)) {
        auto* volItem = new QStandardItem(apptheme::icon(vol.icon), vol.title);
        volItem->setFont(volumeFont);
        volItem->setFlags(Qt::ItemIsEnabled);
        volItem->setSizeHint(QSize(0, 30));
        volItem->setData(static_cast<int>(vol.icon), kIconIdRole);

        for (const helpcontent::Topic& topic : std::as_const(topics_)) {
            if (topic.volumeId != vol.id) {
                continue;
            }
            auto* topicItem = new QStandardItem(apptheme::icon(topic.icon), topic.title);
            topicItem->setSizeHint(QSize(0, 28));
            topicItem->setData(topic.id, kTopicIdRole);
            topicItem->setData(helpcontent::plainTextForSearch(topic), kSearchCorpusRole);
            topicItem->setData(static_cast<int>(topic.icon), kIconIdRole);
            volItem->appendRow(topicItem);
        }
        navModel_->appendRow(volItem);
    }
    navView_->expandAll();
}

HelpDialog* HelpDialog::activeInstance()
{
    return globalHelpInstance().data();
}

void HelpDialog::installGlobalHelpRouter()
{
    static bool installed = false;
    if (installed) {
        return;
    }
    installed = true;
    QObject::connect(&PreferencesBus::instance(), &PreferencesBus::helpRequested,
                     &PreferencesBus::instance(),
                     [](const QString& topicId, const QString& anchor) {
        HelpDialog::openTopic(topicId, anchor, nullptr);
    });
}

QString HelpDialog::topicIdForPage(Page page)
{
    switch (page) {
    case QuickStartPage: return QStringLiteral("quick_start");
    case FolderPage: return QStringLiteral("folder_compare");
    case TextPage: return QStringLiteral("text_compare");
    case TablePage: return QStringLiteral("table_compare");
    case BinaryAndImagePage: return QStringLiteral("binary_compare");
    case SpecialFormatsPage: return QStringLiteral("special_viewers");
    case ShortcutsAndCliPage: return QStringLiteral("shortcuts_menu");
    case SoftwareInformationPage: return QStringLiteral("about_licenses");
    }
    return QStringLiteral("quick_start");
}

HelpDialog* HelpDialog::openTopic(const QString& topicId, const QString& anchor, QWidget* owner)
{
    Q_UNUSED(owner);
    HelpDialog* dialog = globalHelpInstance().data();
    if (!dialog) {
        dialog = new HelpDialog(topicId, nullptr);
        globalHelpInstance() = dialog;
        if (!anchor.isEmpty()) {
            dialog->navigateToTopic(topicId, anchor, false);
            if (!dialog->history_.isEmpty()
                && dialog->historyIndex_ >= 0
                && dialog->historyIndex_ < dialog->history_.size()) {
                dialog->history_[dialog->historyIndex_].anchor = anchor;
            }
        }
    } else {
        if (dialog->searchEdit_ && !dialog->searchEdit_->text().isEmpty()) {
            dialog->searchEdit_->clear();
        }
        dialog->navigateToTopic(topicId, anchor, true);
    }
    if (dialog->isMinimized()) {
        dialog->showNormal();
    } else {
        dialog->show();
    }
    dialog->raise();
    dialog->activateWindow();
    apptheme::applyWindowFrame(dialog, apptheme::isDark());
    return dialog;
}

HelpDialog* HelpDialog::openPage(Page page, QWidget* owner, const QString& anchor)
{
    return openTopic(topicIdForPage(page), anchor, owner);
}

HelpDialog* HelpDialog::openForWorkflow(const QString& workflowId, QWidget* owner)
{
    const helpcontent::HelpTarget target = helpcontent::targetForWorkflow(workflowId);
    return openTopic(target.topicId, target.anchor, owner);
}

void HelpDialog::navigateToTopic(const QString& topicId, const QString& anchor, bool recordHistory)
{
    const helpcontent::Topic* topic = helpcontent::findTopic(topics_, topicId);
    if (!topic && !topics_.isEmpty()) {
        topic = &topics_.first();
    }
    if (!topic) {
        return;
    }

    const bool changed = (currentTopicId_ != topic->id || currentAnchor_ != anchor);
    currentTopicId_ = topic->id;
    currentAnchor_ = anchor;
    if (recordHistory && (history_.isEmpty() || changed)) {
        pushHistory(currentTopicId_, currentAnchor_);
    }

    renderCurrentTopic(currentAnchor_, false);
    syncNavSelection(currentTopicId_);
    updateHistoryButtons();
}

void HelpDialog::navigateTo(int topicIndex, const QString& anchor)
{
    if (topicIndex < 0 || topicIndex >= topics_.size()) {
        topicIndex = 0;
    }
    if (!topics_.isEmpty()) {
        navigateToTopic(topics_.at(topicIndex).id, anchor, true);
    }
}

QString HelpDialog::currentTopicId() const
{
    return currentTopicId_;
}

int HelpDialog::currentTopicIndex() const
{
    const helpcontent::Topic* t = helpcontent::findTopic(topics_, currentTopicId_);
    return t ? t->index : 0;
}

int HelpDialog::currentChapterIndex() const
{
    return currentTopicIndex();
}

int HelpDialog::topicCount() const
{
    return topics_.size();
}

int HelpDialog::volumeCount() const
{
    return volumes_.size();
}

bool HelpDialog::canGoBack() const
{
    return historyIndex_ > 0;
}

bool HelpDialog::canGoForward() const
{
    return historyIndex_ >= 0 && historyIndex_ + 1 < history_.size();
}

void HelpDialog::goBack()
{
    if (!canGoBack()) {
        return;
    }
    --historyIndex_;
    const HistoryEntry& entry = history_.at(historyIndex_);
    navigateToTopic(entry.topicId, entry.anchor, false);
}

void HelpDialog::goForward()
{
    if (!canGoForward()) {
        return;
    }
    ++historyIndex_;
    const HistoryEntry& entry = history_.at(historyIndex_);
    navigateToTopic(entry.topicId, entry.anchor, false);
}

void HelpDialog::goHome()
{
    navigateToTopic(QStringLiteral("quick_start"), QString(), true);
}

void HelpDialog::printCurrentTopic()
{
    const helpcontent::Topic* topic = helpcontent::findTopic(topics_, currentTopicId_);
    if (!topic) {
        return;
    }
    const QString volTitle = helpcontent::volumeTitleForId(volumes_, topic->volumeId);
    printbus::PrintJob job;
    job.title = topic->title;
    job.html = helpcontent::renderTopicHtml(*topic, volTitle, false, true);
    job.suggestedPdfName = QStringLiteral("Compare_Help_%1.pdf").arg(topic->id);
    job.landscape = false;
    printbus::preview(this, job);
}

void HelpDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        refreshContent(false);
    }
}

void HelpDialog::renderCurrentTopic(const QString& anchor, bool preserveScroll)
{
    const helpcontent::Topic* topic = helpcontent::findTopic(topics_, currentTopicId_);
    if (!topic || !browser_) {
        return;
    }
    const QString volTitle = helpcontent::volumeTitleForId(volumes_, topic->volumeId);

    const int scrollPos = (preserveScroll && browser_->verticalScrollBar())
        ? browser_->verticalScrollBar()->value()
        : 0;
    lastRenderedDark_ = apptheme::isDark();
    const qreal basePt = 10.0 + static_cast<qreal>(zoomSteps_);
    browser_->setHtml(helpcontent::renderTopicHtml(*topic, volTitle, lastRenderedDark_, false, basePt));

    if (!anchor.isEmpty()) {
        browser_->scrollToAnchor(anchor);
    } else if (preserveScroll && browser_->verticalScrollBar()) {
        browser_->verticalScrollBar()->setValue(scrollPos);
    } else if (browser_->verticalScrollBar()) {
        browser_->verticalScrollBar()->setValue(0);
    }

    if (findBar_ && findBar_->isVisible() && findEdit_ && !findEdit_->text().trimmed().isEmpty()) {
        rebuildFindMatches(false);
    } else if (searchEdit_ && !searchEdit_->text().trimmed().isEmpty()) {
        applySearchHighlight(searchEdit_->text());
    }
}

void HelpDialog::refreshContent(bool force)
{
    const bool dark = apptheme::isDark();
    if (!force && dark == lastRenderedDark_) {
        return;
    }
    lastRenderedDark_ = dark;

    // Refresh icons for light/dark theme contrast
    if (backButton_) backButton_->setIcon(apptheme::icon(apptheme::IconId::CopyLeft));
    if (forwardButton_) forwardButton_->setIcon(apptheme::icon(apptheme::IconId::CopyRight));
    if (homeButton_) homeButton_->setIcon(apptheme::icon(apptheme::IconId::Home));
    if (findButton_) findButton_->setIcon(apptheme::icon(apptheme::IconId::Search));
    if (printButton_) printButton_->setIcon(apptheme::icon(apptheme::IconId::File));
    if (findPrevButton_) findPrevButton_->setIcon(apptheme::icon(apptheme::IconId::PrevDiff));
    if (findNextButton_) findNextButton_->setIcon(apptheme::icon(apptheme::IconId::NextDiff));
    if (findCloseButton_) findCloseButton_->setIcon(apptheme::icon(apptheme::IconId::Cancel));
    if (navView_ && navView_->viewport()) {
        navView_->viewport()->update();
    }
    renderCurrentTopic(QString(), true);
}

void HelpDialog::onSearchTextChanged(const QString& query)
{
    auto* proxy = static_cast<TopicFilterProxyModel*>(navProxy_);
    proxy->setQuery(query);
    navView_->expandAll();

    const QString trimmed = query.trimmed();
    const int matchCount = proxy->visibleTopicCount();
    if (trimmed.isEmpty()) {
        searchHintLabel_->hide();
        syncNavSelection(currentTopicId_);
        applySearchHighlight(QString());
        return;
    }

    if (matchCount == 0) {
        searchHintLabel_->setText(i18n::tr("未找到包含“%1”的帮助主题").arg(trimmed));
        searchHintLabel_->show();
        applySearchHighlight(QString());
        return;
    }

    searchHintLabel_->setText(i18n::tr("找到 %1 个匹配主题").arg(matchCount));
    searchHintLabel_->show();

    const QModelIndex currentVisible = proxy->findTopicProxyIndex(currentTopicId_);
    if (currentVisible.isValid()) {
        syncingSelection_ = true;
        navView_->setCurrentIndex(currentVisible);
        syncingSelection_ = false;
        applySearchHighlight(trimmed);
    } else {
        const QModelIndex firstIdx = proxy->firstVisibleTopicIndex();
        if (firstIdx.isValid()) {
            const QString targetId = firstIdx.data(kTopicIdRole).toString();
            navigateToTopic(targetId, QString(), false);
        }
    }
}

void HelpDialog::onNavCurrentChanged(const QModelIndex& current)
{
    if (syncingSelection_ || !current.isValid()) {
        return;
    }
    const QString topicId = current.data(kTopicIdRole).toString();
    if (!topicId.isEmpty() && topicId != currentTopicId_) {
        navigateToTopic(topicId, QString(), true);
    }
}

void HelpDialog::onAnchorClicked(const QUrl& url)
{
    if (url.scheme() == QLatin1String("topic")) {
        QString targetId = url.host().trimmed();
        if (targetId.isEmpty()) {
            targetId = url.path().trimmed();
            while (targetId.startsWith(QLatin1Char('/'))) {
                targetId.remove(0, 1);
            }
        }
        if (!targetId.isEmpty()) {
            navigateToTopic(targetId, url.fragment(), true);
        }
        return;
    }

    if (url.scheme().isEmpty() && !url.fragment().isEmpty()) {
        currentAnchor_ = url.fragment();
        browser_->scrollToAnchor(currentAnchor_);
        return;
    }

    // Strict allowlist: only open the official GitHub repository link on explicit user click.
    if (url.toString() == helpcontent::repositoryUrl()) {
        QDesktopServices::openUrl(url);
    }
}

void HelpDialog::syncNavSelection(const QString& topicId)
{
    if (syncingSelection_ || !navView_ || !navProxy_) {
        return;
    }
    auto* proxy = static_cast<TopicFilterProxyModel*>(navProxy_);
    const QModelIndex idx = proxy->findTopicProxyIndex(topicId);
    if (!idx.isValid()) {
        return;
    }
    syncingSelection_ = true;
    navView_->expand(idx.parent());
    navView_->setCurrentIndex(idx);
    navView_->scrollTo(idx);
    syncingSelection_ = false;
}

void HelpDialog::updateHistoryButtons()
{
    if (backButton_) {
        backButton_->setEnabled(canGoBack());
    }
    if (forwardButton_) {
        forwardButton_->setEnabled(canGoForward());
    }
}

void HelpDialog::pushHistory(const QString& topicId, const QString& anchor)
{
    if (historyIndex_ >= 0 && historyIndex_ + 1 < history_.size()) {
        history_.resize(historyIndex_ + 1);
    }
    if (!history_.isEmpty()
        && history_.last().topicId == topicId
        && history_.last().anchor == anchor) {
        historyIndex_ = history_.size() - 1;
        return;
    }
    history_.append({topicId, anchor});
    if (history_.size() > kMaxHistoryEntries) {
        history_.removeFirst();
    }
    historyIndex_ = history_.size() - 1;
}

QString HelpDialog::softwareInformationText()
{
    return helpcontent::softwareInformationText();
}

void HelpDialog::copySoftwareInformation()
{
    QGuiApplication::clipboard()->setText(softwareInformationText());
}

void HelpDialog::saveDiagnosticReport()
{
    const QString suggested = i18n::tr("Compare_Diagnostic_%1.txt")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));
    const QString path = QFileDialog::getSaveFileName(
        this, i18n::tr("保存诊断报告"), suggested, i18n::tr("文本文件 (*.txt)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!diagnostics::saveReport(path, &error)) {
        QMessageBox::warning(this, i18n::tr("保存失败"), error);
        return;
    }
    QMessageBox::information(this, i18n::tr("保存完成"), i18n::tr("诊断报告已保存。"));
}
