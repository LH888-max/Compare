#include "helpdialog.h"

#include "apptheme.h"
#include "diagnosticreport.h"
#include "preferencesbus.h"
#include "smoothscroll.h"

#include <QAbstractItemView>
#include <QClipboard>
#include <QDateTime>
#include <QEvent>
#include <QFileDialog>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QSortFilterProxyModel>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QTabBar>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QVBoxLayout>

namespace {

constexpr int kChapterIndexRole = Qt::UserRole + 1;
constexpr int kSearchCorpusRole = Qt::UserRole + 2;

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QPointer<HelpDialog>& globalHelpInstance()
{
    static QPointer<HelpDialog> instance;
    return instance;
}

class ChapterFilterProxyModel final : public QSortFilterProxyModel {
public:
    explicit ChapterFilterProxyModel(QObject* parent = nullptr)
        : QSortFilterProxyModel(parent) {}

    void setQuery(const QString& query)
    {
        const QString trimmed = query.trimmed();
        if (query_ == trimmed) return;
        query_ = trimmed;
        invalidateFilter();
    }

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override
    {
        if (query_.isEmpty()) return true;
        const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
        const QString corpus = idx.data(kSearchCorpusRole).toString();
        return corpus.contains(query_, Qt::CaseInsensitive);
    }

private:
    QString query_;
};

QTextBrowser* createChapterBrowser(const QString& html, const QString& objectName, QWidget* parent)
{
    auto* result = new QTextBrowser(parent);
    result->setObjectName(objectName);
    result->setFrameShape(QFrame::NoFrame);
    result->document()->setDocumentMargin(22);
    result->setHtml(html);
    result->setOpenExternalLinks(false);
    smoothscroll::install(result);
    return result;
}

} // namespace

HelpDialog::HelpDialog(Page page, QWidget* parent)
    : QDialog(parent,
              Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint
                  | Qt::WindowMinimizeButtonHint | Qt::WindowMaximizeButtonHint
                  | Qt::WindowCloseButtonHint),
      chapters_(helpcontent::chapters()),
      tabs_(new QTabWidget(this))
{
    setObjectName(QStringLiteral("helpDialog"));
    setProperty("bfcThemeAware", true);
    setWindowTitle(text("帮助中心 - Compare 对比大师"));
    setModal(false);
    setWindowModality(Qt::NonModal);
    resize(860, 580);
    setMinimumSize(680, 460);
    setAttribute(Qt::WA_DeleteOnClose);

    auto* sidebar = new QWidget(this);
    sidebar->setObjectName(QStringLiteral("helpSidebar"));
    sidebar->setFixedWidth(226);

    searchEdit_ = new QLineEdit(sidebar);
    searchEdit_->setObjectName(QStringLiteral("helpSearchEdit"));
    searchEdit_->setPlaceholderText(text("搜索目录或帮助正文..."));
    searchEdit_->setClearButtonEnabled(true);

    searchHintLabel_ = new QLabel(sidebar);
    searchHintLabel_->setObjectName(QStringLiteral("helpSearchHint"));
    searchHintLabel_->setProperty("secondaryText", true);
    searchHintLabel_->setWordWrap(true);
    searchHintLabel_->hide();

    navModel_ = new QStandardItemModel(this);
    navProxy_ = new ChapterFilterProxyModel(this);
    navProxy_->setSourceModel(navModel_);

    navView_ = new QListView(sidebar);
    navView_->setObjectName(QStringLiteral("helpNav"));
    navView_->setModel(navProxy_);
    navView_->setFrameShape(QFrame::NoFrame);
    navView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    navView_->setSelectionMode(QAbstractItemView::SingleSelection);
    navView_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    navView_->setUniformItemSizes(true);
    navView_->setIconSize(QSize(16, 16));
    navView_->setSpacing(2);
    smoothscroll::install(navView_);

    auto* sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(10, 10, 10, 10);
    sidebarLayout->setSpacing(8);
    sidebarLayout->addWidget(searchEdit_);
    sidebarLayout->addWidget(searchHintLabel_);
    sidebarLayout->addWidget(navView_, 1);

    tabs_->setObjectName(QStringLiteral("helpTabs"));
    tabs_->setDocumentMode(true);
    tabs_->tabBar()->hide();

    lastRenderedDark_ = apptheme::isDark();
    browsers_.reserve(chapters_.size());
    for (const helpcontent::Chapter& ch : std::as_const(chapters_)) {
        const QString html = helpcontent::renderChapterHtml(ch, lastRenderedDark_);
        QTextBrowser* view = createChapterBrowser(html, ch.objectName, tabs_);
        browsers_.append(view);
        tabs_->addTab(view, ch.title);

        auto* item = new QStandardItem(apptheme::icon(ch.icon), ch.title);
        item->setSizeHint(QSize(0, 34));
        item->setData(ch.index, kChapterIndexRole);
        const QString corpus = ch.title + QLatin1Char(' ') + ch.subtitle + QLatin1Char(' ')
            + ch.keywords.join(QLatin1Char(' ')) + QLatin1Char(' ') + view->toPlainText();
        item->setData(corpus, kSearchCorpusRole);
        navModel_->appendRow(item);
    }

    auto* sep = new QFrame(this);
    sep->setFrameShape(QFrame::VLine);
    sep->setFrameShadow(QFrame::Plain);

    auto* body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    body->addWidget(sidebar);
    body->addWidget(sep);
    body->addWidget(tabs_, 1);

    auto* bottomDivider = new QFrame(this);
    bottomDivider->setFrameShape(QFrame::HLine);
    bottomDivider->setFrameShadow(QFrame::Plain);

    auto* copyButton = new QPushButton(text("复制软件信息"), this);
    copyButton->setObjectName(QStringLiteral("copySoftwareInformationButton"));
    auto* diagnosticButton = new QPushButton(text("保存诊断报告..."), this);
    diagnosticButton->setObjectName(QStringLiteral("saveDiagnosticReportButton"));
    auto* closeButton = new QPushButton(text("关闭"), this);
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
    layout->addLayout(body, 1);
    layout->addWidget(bottomDivider);
    layout->addLayout(buttons);

    connect(searchEdit_, &QLineEdit::textChanged, this, &HelpDialog::onSearchTextChanged);
    connect(navView_->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &HelpDialog::onNavCurrentChanged);
    connect(tabs_, &QTabWidget::currentChanged, this, [this](int idx) {
        syncNavSelection(idx);
        if (searchEdit_ && !searchEdit_->text().trimmed().isEmpty()) {
            applySearchHighlight(searchEdit_->text());
        }
    });
    connect(copyButton, &QPushButton::clicked, this, &HelpDialog::copySoftwareInformation);
    connect(diagnosticButton, &QPushButton::clicked, this, &HelpDialog::saveDiagnosticReport);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::close);
    connect(&PreferencesBus::instance(), &PreferencesBus::themeChanged, this, [this]() {
        refreshContent(false);
        apptheme::applyWindowFrame(this, apptheme::isDark());
    });

    navigateTo(static_cast<int>(page));
}

HelpDialog* HelpDialog::openPage(Page page, QWidget* owner, const QString& anchor)
{
    HelpDialog* dialog = owner ? owner->findChild<HelpDialog*>(QStringLiteral("helpDialog")) : nullptr;
    if (!dialog) {
        HelpDialog* existing = globalHelpInstance().data();
        if (existing && (existing->parentWidget() == owner || !owner)) {
            dialog = existing;
        }
    }
    if (!dialog) {
        dialog = new HelpDialog(page, owner);
        globalHelpInstance() = dialog;
    }
    if (dialog->searchEdit_ && !dialog->searchEdit_->text().isEmpty()) {
        dialog->searchEdit_->clear();
    }
    dialog->navigateTo(static_cast<int>(page), anchor);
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

HelpDialog* HelpDialog::openForWorkflow(const QString& workflowId, QWidget* owner)
{
    const helpcontent::WorkflowTarget target = helpcontent::targetForWorkflow(workflowId);
    return openPage(static_cast<Page>(target.chapterIndex), owner, target.anchor);
}

void HelpDialog::navigateTo(int chapterIndex, const QString& anchor)
{
    if (chapterIndex < 0 || chapterIndex >= tabs_->count()) {
        chapterIndex = 0;
    }
    tabs_->setCurrentIndex(chapterIndex);
    syncNavSelection(chapterIndex);
    if (!anchor.isEmpty() && chapterIndex < browsers_.size() && browsers_.at(chapterIndex)) {
        browsers_.at(chapterIndex)->scrollToAnchor(anchor);
    }
}

int HelpDialog::currentChapterIndex() const
{
    return tabs_ ? tabs_->currentIndex() : 0;
}

void HelpDialog::changeEvent(QEvent* event)
{
    QDialog::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        refreshContent(false);
    }
}

void HelpDialog::refreshContent(bool force)
{
    const bool dark = apptheme::isDark();
    if (!force && dark == lastRenderedDark_) {
        return;
    }
    lastRenderedDark_ = dark;
    for (int i = 0; i < browsers_.size() && i < chapters_.size(); ++i) {
        QTextBrowser* target = browsers_.at(i);
        if (!target) continue;
        const int scrollPos = target->verticalScrollBar() ? target->verticalScrollBar()->value() : 0;
        target->setHtml(helpcontent::renderChapterHtml(chapters_.at(i), dark));
        if (target->verticalScrollBar()) target->verticalScrollBar()->setValue(scrollPos);
        if (QStandardItem* item = navModel_->item(i)) {
            item->setIcon(apptheme::icon(chapters_.at(i).icon));
        }
    }
    if (searchEdit_ && !searchEdit_->text().trimmed().isEmpty()) {
        applySearchHighlight(searchEdit_->text());
    }
}

void HelpDialog::onSearchTextChanged(const QString& query)
{
    auto* proxy = static_cast<ChapterFilterProxyModel*>(navProxy_);
    proxy->setQuery(query);

    const QString trimmed = query.trimmed();
    const int matchCount = navProxy_->rowCount();
    if (trimmed.isEmpty()) {
        searchHintLabel_->hide();
        syncNavSelection(tabs_->currentIndex());
        applySearchHighlight(QString());
        return;
    }

    if (matchCount == 0) {
        searchHintLabel_->setText(text("未找到包含“%1”的帮助章节").arg(trimmed));
        searchHintLabel_->show();
        applySearchHighlight(QString());
        return;
    }

    searchHintLabel_->setText(text("找到 %1 个匹配章节").arg(matchCount));
    searchHintLabel_->show();

    bool currentVisible = false;
    const int curIdx = tabs_->currentIndex();
    for (int row = 0; row < matchCount; ++row) {
        const QModelIndex proxyIdx = navProxy_->index(row, 0);
        if (proxyIdx.data(kChapterIndexRole).toInt() == curIdx) {
            currentVisible = true;
            syncingSelection_ = true;
            navView_->setCurrentIndex(proxyIdx);
            syncingSelection_ = false;
            break;
        }
    }
    if (!currentVisible) {
        const QModelIndex firstIdx = navProxy_->index(0, 0);
        const int targetChapter = firstIdx.data(kChapterIndexRole).toInt();
        syncingSelection_ = true;
        navView_->setCurrentIndex(firstIdx);
        tabs_->setCurrentIndex(targetChapter);
        syncingSelection_ = false;
    }
    applySearchHighlight(trimmed);
}

void HelpDialog::onNavCurrentChanged(const QModelIndex& current)
{
    if (syncingSelection_ || !current.isValid()) return;
    const int chapterIndex = current.data(kChapterIndexRole).toInt();
    if (chapterIndex >= 0 && chapterIndex < tabs_->count()) {
        syncingSelection_ = true;
        tabs_->setCurrentIndex(chapterIndex);
        syncingSelection_ = false;
    }
}

void HelpDialog::syncNavSelection(int chapterIndex)
{
    if (syncingSelection_ || !navView_ || !navProxy_) return;
    syncingSelection_ = true;
    for (int row = 0; row < navProxy_->rowCount(); ++row) {
        const QModelIndex proxyIdx = navProxy_->index(row, 0);
        if (proxyIdx.data(kChapterIndexRole).toInt() == chapterIndex) {
            navView_->setCurrentIndex(proxyIdx);
            break;
        }
    }
    syncingSelection_ = false;
}

void HelpDialog::applySearchHighlight(const QString& query)
{
    const QString trimmed = query.trimmed();
    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
    QTextCharFormat fmt;
    fmt.setBackground(tk.warningBg);
    fmt.setForeground(tk.textPrimary);

    const int curIdx = tabs_->currentIndex();
    for (int i = 0; i < browsers_.size(); ++i) {
        QTextBrowser* view = browsers_.at(i);
        if (!view) continue;
        if (trimmed.isEmpty() || i != curIdx) {
            view->setExtraSelections({});
            continue;
        }
        QList<QTextEdit::ExtraSelection> selections;
        QTextDocument* doc = view->document();
        QTextCursor cursor(doc);
        bool scrolled = false;
        while (!cursor.isNull() && !cursor.atEnd()) {
            cursor = doc->find(trimmed, cursor);
            if (!cursor.isNull()) {
                QTextEdit::ExtraSelection sel;
                sel.cursor = cursor;
                sel.format = fmt;
                selections.append(sel);
                if (!scrolled) {
                    view->setTextCursor(cursor);
                    view->ensureCursorVisible();
                    scrolled = true;
                }
            }
        }
        view->setExtraSelections(selections);
    }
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
    const QString suggested = text("Compare_Diagnostic_%1.txt")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));
    const QString path = QFileDialog::getSaveFileName(
        this, text("保存诊断报告"), suggested, text("文本文件 (*.txt)"));
    if (path.isEmpty()) {
        return;
    }
    QString error;
    if (!diagnostics::saveReport(path, &error)) {
        QMessageBox::warning(this, text("保存失败"), error);
        return;
    }
    QMessageBox::information(this, text("保存完成"), text("诊断报告已保存。"));
}
