#include "homepagewidget.h"

#include "apptheme.h"
#include "appversion.h"
#include "comparewindow.h"
#include "homedropzone.h"
#include "homesessiondetailcard.h"
#include "smoothscroll.h"
#include "i18n.h"

#include <QAbstractButton>
#include <QApplication>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSet>
#include <QShortcut>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <map>
#include <memory>

namespace {

struct WorkflowCardInfo {
    const char* id;
    const char* icon;
    const char* title;
    const char* description;
};

const WorkflowCardInfo kWorkflows[] = {
    {"binary", "binary", i18n::trNoop("二进制比较"), i18n::trNoop("64 位流式 Hex 编辑")},
    {"folder", "foldercompare", i18n::trNoop("文件夹比较"), i18n::trNoop("目录对比、过滤与快照")},
    {"foldersync", "sync", i18n::trNoop("文件夹同步"), i18n::trNoop("双向/镜像同步预览、冲突裁决与覆盖前备份")},
    {"text", "text", i18n::trNoop("文本比较"), i18n::trNoop("行词差异与语法高亮")},
    {"merge", "merge", i18n::trNoop("三方文本合并"), i18n::trNoop("基于基准文件解决左右冲突并输出")},
    {"foldermerge", "foldermerge", i18n::trNoop("三方文件夹合并"), i18n::trNoop("分析三方目录差异并安全输出")},
    {"image", "image", i18n::trNoop("图像比较"), i18n::trNoop("并排热力图、卷帘滑块与洋葱皮")},
    {"archive", "archive", i18n::trNoop("压缩包比较"), i18n::trNoop("比对 ZIP/TAR/GZ/7z/RAR 条目下钻，支持 ZIP/TAR 写入同步")},
    {"table", "table", i18n::trNoop("表格比较"), i18n::trNoop("CSV / XLSX / XLS / ODS / SQLite 比对")},
    {"executable", "executable", i18n::trNoop("EXE / DLL 信息"), i18n::trNoop("比对 PE 架构与版本资源元数据")},
    {"media", "media", i18n::trNoop("媒体标签"), i18n::trNoop("比对音视频编码参数与元数据标签")},
    {"registry", "registry", i18n::trNoop("注册表比较"), i18n::trNoop("比对 .reg 文件与本机注册表只读快照")}
};

class PrimaryWorkflowCard final : public QAbstractButton {
public:
    PrimaryWorkflowCard(const WorkflowCardInfo& info, QWidget* parent = nullptr)
        : QAbstractButton(parent),
          workflowId_(QString::fromLatin1(info.id)),
          iconName_(QString::fromLatin1(info.icon)),
          title_(i18n::tr(info.title)),
          desc_(i18n::tr(info.description))
    {
        setObjectName(QStringLiteral("homePrimaryAction_") + workflowId_);
        setFixedHeight(114);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_Hover, true);
        setCursor(Qt::PointingHandCursor);
        setAccessibleName(i18n::tr("打开") + title_);
        setProperty("bfcThemeAware", true);
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const bool dark = apptheme::isDark();
        const apptheme::Tokens tk = apptheme::tokens(dark);
        const bool hovered = underMouse();
        const bool pressed = isDown();
        const QRectF cardRect = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -2.5);

        painter.setPen(Qt::NoPen);
        painter.setBrush(tk.shadow);
        painter.drawRoundedRect(cardRect.translated(0.0, 2.0), 13.0, 13.0);

        const QColor fill = pressed ? tk.accentSoft : (hovered ? tk.hoverSurface : tk.surface);
        const QColor border = (hovered || hasFocus()) ? tk.accent : tk.border;
        painter.setBrush(fill);
        painter.setPen(QPen(border, 1.0));
        painter.drawRoundedRect(cardRect, 13.0, 13.0);

        const QRectF badgeRect(cardRect.left() + 14.0, cardRect.top() + 14.0, 38.0, 38.0);
        painter.setPen(Qt::NoPen);
        painter.setBrush(tk.accentSoft);
        painter.drawRoundedRect(badgeRect, 10.0, 10.0);

        const qreal dpr = devicePixelRatioF() > 0.0 ? devicePixelRatioF() : 1.0;
        const QPixmap pm = apptheme::renderIcon(iconName_, QSize(19, 19), tk.accent, dpr);
        const QPointF iconPos(badgeRect.center().x() - 9.5, badgeRect.center().y() - 9.5);
        painter.drawPixmap(iconPos, pm);

        const int textLeft = static_cast<int>(cardRect.left()) + 14;
        const int textWidth = qMax(20, static_cast<int>(cardRect.width()) - 28);
        const int titleTop = static_cast<int>(badgeRect.bottom()) + 9;

        QFont titleFont = font();
        titleFont.setWeight(QFont::DemiBold);
        if (titleFont.pointSizeF() > 1.0) {
            titleFont.setPointSizeF(titleFont.pointSizeF() + 1.0);
        }
        painter.setFont(titleFont);
        painter.setPen(tk.textPrimary);
        const QFontMetrics titleFm(titleFont);
        painter.drawText(QRect(textLeft, titleTop, textWidth, titleFm.height()),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         titleFm.elidedText(title_, Qt::ElideRight, textWidth));

        QFont descFont = font();
        if (descFont.pointSizeF() > 1.0) {
            descFont.setPointSizeF(qMax(8.0, descFont.pointSizeF() - 1.0));
        }
        painter.setFont(descFont);
        painter.setPen(tk.textSecondary);
        const QFontMetrics descFm(descFont);
        painter.drawText(QRect(textLeft, titleTop + titleFm.height() + 3, textWidth, descFm.height()),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         descFm.elidedText(desc_, Qt::ElideRight, textWidth));
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (event && (event->key() == Qt::Key_Return
                      || event->key() == Qt::Key_Enter
                      || event->key() == Qt::Key_Space)) {
            click();
            event->accept();
            return;
        }
        QAbstractButton::keyPressEvent(event);
    }

private:
    QString workflowId_;
    QString iconName_;
    QString title_;
    QString desc_;
};

class SecondaryWorkflowTile final : public QAbstractButton {
public:
    SecondaryWorkflowTile(const WorkflowCardInfo& info, QWidget* parent = nullptr)
        : QAbstractButton(parent),
          workflowId_(QString::fromLatin1(info.id)),
          iconName_(QString::fromLatin1(info.icon)),
          title_(i18n::tr(info.title))
    {
        setObjectName(QStringLiteral("workflowCard_") + workflowId_);
        setFixedHeight(42);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_Hover, true);
        setCursor(Qt::PointingHandCursor);
        setAccessibleName(i18n::tr("新建") + title_ + i18n::tr("会话"));
        setToolTip(i18n::tr(info.description));
        setProperty("bfcThemeAware", true);
    }

    void setEdgeFlags(bool rightEdge, bool bottomRow)
    {
        rightEdge_ = rightEdge;
        bottomRow_ = bottomRow;
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
        const bool hovered = underMouse();
        const bool pressed = isDown();

        if (pressed) {
            painter.fillRect(rect(), tk.accentSoft);
        } else if (hovered) {
            painter.fillRect(rect(), tk.hoverSurface);
        }

        if (hasFocus()) {
            painter.setPen(QPen(tk.accent, 1.0));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        }

        if (!rightEdge_) {
            painter.fillRect(QRect(width() - 1, 0, 1, height()), tk.border);
        }
        if (!bottomRow_) {
            painter.fillRect(QRect(0, height() - 1, width(), 1), tk.border);
        }

        const qreal dpr = devicePixelRatioF() > 0.0 ? devicePixelRatioF() : 1.0;
        const QColor iconColor = hovered ? tk.accent : tk.textSecondary;
        const QPixmap pm = apptheme::renderIcon(iconName_, QSize(16, 16), iconColor, dpr);
        painter.drawPixmap(QPointF(12.0, (height() - 16.0) / 2.0), pm);

        QFont labelFont = font();
        labelFont.setWeight(QFont::Medium);
        painter.setFont(labelFont);
        painter.setPen(hovered ? tk.accent : tk.textPrimary);
        const QRect textRect = rect().adjusted(37, 0, -10, 0);
        const QFontMetrics fm(labelFont);
        painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                         fm.elidedText(title_, Qt::ElideRight, textRect.width()));
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (event && (event->key() == Qt::Key_Return
                      || event->key() == Qt::Key_Enter
                      || event->key() == Qt::Key_Space)) {
            click();
            event->accept();
            return;
        }
        QAbstractButton::keyPressEvent(event);
    }

private:
    QString workflowId_;
    QString iconName_;
    QString title_;
    bool rightEdge_ = false;
    bool bottomRow_ = false;
};

} // namespace

HomePageWidget::HomePageWidget(CompareWindow* workspace, QWidget* parent)
    : QWidget(parent), workspace_(workspace)
{
    setObjectName(QStringLiteral("workbenchPage"));
    setProperty("bfcThemeAware", true);
    setFocusPolicy(Qt::StrongFocus);

    auto* outerRow = new QHBoxLayout(this);
    outerRow->setContentsMargins(0, 0, 0, 0);
    outerRow->setSpacing(0);

    sessionRail_ = new HomeSessionRail(this);
    connect(sessionRail_, &HomeSessionRail::searchTextEdited,
            this, &HomePageWidget::setSessionSearchText);
    connect(sessionRail_, &HomeSessionRail::folderFilterSelected, this, [this](const QString& f) {
        selectedFolderFilter_ = f;
        refreshSessions();
    });
    connect(sessionRail_, &HomeSessionRail::folderExpandedToggled, this, [this](const QString& path) {
        collapsedFolders_[path] = !collapsedFolders_.value(path, false);
        refreshSessions();
    });
    connect(sessionRail_, &HomeSessionRail::folderBatchOpenRequested, this, [this](const QString& path) {
        if (workspace_) workspace_->openHomeSessionFolder(path);
    });
    connect(sessionRail_, &HomeSessionRail::createFolderRequested, this, [this](const QString& parentPath) {
        if (workspace_) workspace_->promptCreateHomeSessionFolder(parentPath);
    });
    connect(sessionRail_, &HomeSessionRail::renameFolderRequested, this, [this](const QString& path) {
        if (workspace_) workspace_->promptRenameHomeSessionFolder(path);
    });
    connect(sessionRail_, &HomeSessionRail::deleteFolderRequested, this, [this](const QString& path) {
        if (workspace_) workspace_->promptDeleteHomeSessionFolder(path);
    });
    connect(sessionRail_, &HomeSessionRail::editFolderRulesRequested, this, [this](const QString& path) {
        if (workspace_) workspace_->editHomeSessionFolderRules(path);
    });
    connect(sessionRail_, &HomeSessionRail::sessionDroppedOnFolder, this, [this](int src, const QString& path) {
        if (workspace_) workspace_->setHomeSessionFolder(src, path);
    });
    connect(sessionRail_, &HomeSessionRail::folderDroppedOnFolder, this, [this](const QString& src, const QString& dst) {
        if (workspace_) workspace_->moveHomeSessionFolder(src, dst);
    });
    connect(sessionRail_, &HomeSessionRail::sessionInheritRulesToggled, this, [this](int src, bool inh) {
        if (workspace_) workspace_->setHomeSessionInheritRules(src, inh);
    });
    connect(sessionRail_, &HomeSessionRail::sessionSelected,
            this, &HomePageWidget::selectHomeSession);
    connect(sessionRail_, &HomeSessionRail::sessionOpened, this, [this](const QString& group, int src) {
        if (workspace_) workspace_->openHomeSession(group, src);
    });
    connect(sessionRail_, &HomeSessionRail::openSelectedRequested,
            this, &HomePageWidget::openSelectedHomeSession);
    connect(sessionRail_, &HomeSessionRail::pinSessionRequested, this, [this](int src) {
        if (workspace_) workspace_->togglePinHomeSession(src);
    });
    connect(sessionRail_, &HomeSessionRail::assignFolderRequested, this, [this](int src) {
        if (workspace_) workspace_->promptHomeSessionFolder(src);
    });
    connect(sessionRail_, &HomeSessionRail::utilityActivated,
            this, &HomePageWidget::activateWorkflow);
    outerRow->addWidget(sessionRail_, 0);

    primaryScroll_ = new QScrollArea(this);
    primaryScroll_->setObjectName(QStringLiteral("homePrimaryArea"));
    primaryScroll_->setProperty("homeCanvas", true);
    primaryScroll_->setFrameShape(QFrame::NoFrame);
    primaryScroll_->setWidgetResizable(true);
    primaryScroll_->setFocusPolicy(Qt::NoFocus);
    smoothscroll::install(primaryScroll_);

    auto* canvasHost = new QWidget(primaryScroll_);
    canvasHost->setProperty("homeCanvasHost", true);
    auto* canvasHBox = new QHBoxLayout(canvasHost);
    canvasHBox->setContentsMargins(24, 22, 24, 22);
    canvasHBox->setSpacing(0);
    canvasHBox->addStretch(1);

    centeredCol_ = new QWidget(canvasHost);
    centeredCol_->setMaximumWidth(1040);
    centeredCol_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* col = new QVBoxLayout(centeredCol_);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(18);

    // Header row
    auto* headerRow = new QHBoxLayout();
    headerRow->setContentsMargins(0, 0, 0, 0);
    headerRow->setSpacing(12);

    brandIconLabel_ = new QLabel(centeredCol_);
    brandIconLabel_->setObjectName(QStringLiteral("brandIcon"));
    brandIconLabel_->setFixedSize(32, 32);
    brandIconLabel_->setScaledContents(true);
    brandIconLabel_->setProperty("source", QUrl(QStringLiteral("qrc:/app/app_icon_1024.png")));
    const QIcon appIcon = (qApp && !qApp->windowIcon().isNull())
        ? qApp->windowIcon()
        : QIcon(QStringLiteral(":/app/app_icon.ico"));
    brandIconLabel_->setPixmap(appIcon.pixmap(QSize(32, 32)));
    headerRow->addWidget(brandIconLabel_, 0, Qt::AlignVCenter);

    auto* titleCol = new QVBoxLayout();
    titleCol->setContentsMargins(0, 0, 0, 0);
    titleCol->setSpacing(2);
    auto* titleTop = new QHBoxLayout();
    titleTop->setContentsMargins(0, 0, 0, 0);
    titleTop->setSpacing(8);
    auto* heroTitle = new QLabel(i18n::tr("开始新的比较"), centeredCol_);
    heroTitle->setProperty("homeHeroTitle", true);
    titleTop->addWidget(heroTitle);
    auto* verPill = new QLabel(QStringLiteral(BINARY_FILE_COMPARER_VERSION), centeredCol_);
    verPill->setProperty("homeVersionPill", true);
    titleTop->addWidget(verPill, 0, Qt::AlignVCenter);
    titleTop->addStretch(1);
    titleCol->addLayout(titleTop);

    auto* heroSub = new QLabel(
        i18n::tr("选择比较类型、拖入文件，或从左侧继续最近会话"), centeredCol_);
    heroSub->setProperty("mutedHint", true);
    heroSub->setWordWrap(true);
    titleCol->addWidget(heroSub);
    headerRow->addLayout(titleCol, 1);

    clipboardBtn_ = new QPushButton(i18n::tr("剪贴板比较"), centeredCol_);
    clipboardBtn_->setObjectName(QStringLiteral("homeClipboardCompareButton"));
    clipboardBtn_->setProperty("homeClipAction", true);
    clipboardBtn_->setMinimumHeight(32);
    clipboardBtn_->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    clipboardBtn_->setIconSize(QSize(14, 14));
    clipboardBtn_->setFocusPolicy(Qt::StrongFocus);
    clipboardBtn_->setAccessibleName(i18n::tr("剪贴板比较"));
    clipboardBtn_->setToolTip(i18n::tr("新建剪贴板文本比较，粘贴两段文本即时对比 (Ctrl+Shift+C)"));
    connect(clipboardBtn_, &QPushButton::clicked, this, [this]() {
        activateWorkflow(QStringLiteral("clipboard"));
    });
    headerRow->addWidget(clipboardBtn_, 0, Qt::AlignVCenter);

    auto* switcherFrame = new QFrame(centeredCol_);
    switcherFrame->setObjectName(QStringLiteral("themeModeSwitcher"));
    switcherFrame->setProperty("homeThemeSwitcher", true);
    switcherFrame->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    auto* swRow = new QHBoxLayout(switcherFrame);
    swRow->setContentsMargins(3, 3, 3, 3);
    swRow->setSpacing(2);
    auto makeThemeBtn = [this, switcherFrame, swRow](const QString& mode,
                                                     const QString& label,
                                                     const QString& tip) -> QPushButton* {
        auto* btn = new QPushButton(label, switcherFrame);
        btn->setObjectName(QStringLiteral("themeMode_") + mode);
        btn->setProperty("homeThemeSegment", true);
        btn->setCheckable(true);
        btn->setMinimumHeight(26);
        btn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        btn->setIconSize(QSize(12, 12));
        btn->setFocusPolicy(Qt::TabFocus);
        btn->setAccessibleName(tip);
        btn->setToolTip(tip);
        connect(btn, &QPushButton::clicked, this, [this, mode]() {
            if (workspace_) workspace_->setThemeMode(mode);
        });
        swRow->addWidget(btn);
        return btn;
    };
    themeSystemBtn_ = makeThemeBtn(QStringLiteral("system"), i18n::tr("系统"),
                                   i18n::tr("跟随 Windows 系统浅/深主题"));
    themeLightBtn_ = makeThemeBtn(QStringLiteral("light"), i18n::tr("浅色"),
                                  i18n::tr("切换到现代浅色主题"));
    themeDarkBtn_ = makeThemeBtn(QStringLiteral("dark"), i18n::tr("深色"),
                                 i18n::tr("切换到现代深色主题"));
    headerRow->addWidget(switcherFrame, 0, Qt::AlignVCenter);
    col->addLayout(headerRow);

    // Drop zone
    dropZone_ = new HomeDropZone(centeredCol_);
    connect(dropZone_, &HomeDropZone::urlsDropped, this, [this](const QVariantList& urls) {
        if (workspace_) workspace_->openDroppedUrls(urls);
    });
    connect(dropZone_, &HomeDropZone::quickStartRequested, this, [this]() {
        if (workspace_) workspace_->openCmdPalette();
    });
    col->addWidget(dropZone_);

    // Primary 4 cards
    auto* primarySection = new QVBoxLayout();
    primarySection->setContentsMargins(0, 0, 0, 0);
    primarySection->setSpacing(10);
    auto* primaryTitle = new QLabel(i18n::tr("常用比较"), centeredCol_);
    primaryTitle->setProperty("homeSectionTitle", true);
    primarySection->addWidget(primaryTitle);

    primaryGridHost_ = new QWidget(centeredCol_);
    primaryGridHost_->setObjectName(QStringLiteral("homePrimaryActions"));
    primaryGrid_ = new QGridLayout(primaryGridHost_);
    primaryGrid_->setContentsMargins(0, 0, 0, 0);
    primaryGrid_->setHorizontalSpacing(12);
    primaryGrid_->setVerticalSpacing(12);
    const int primaryIndices[] = {3, 0, 1, 8};
    for (int idx : primaryIndices) {
        auto* card = new PrimaryWorkflowCard(kWorkflows[idx], primaryGridHost_);
        const QString wfId = QString::fromLatin1(kWorkflows[idx].id);
        connect(card, &QAbstractButton::clicked, this, [this, wfId]() { activateWorkflow(wfId); });
        primaryCards_.append(card);
    }
    primarySection->addWidget(primaryGridHost_);
    col->addLayout(primarySection);

    // Secondary 8 tools in unified hairline-divided panel
    auto* secSection = new QVBoxLayout();
    secSection->setContentsMargins(0, 0, 0, 0);
    secSection->setSpacing(8);
    auto* secTitle = new QLabel(i18n::tr("更多比较与合并工具"), centeredCol_);
    secTitle->setProperty("homeSectionTitle", true);
    secSection->addWidget(secTitle);

    auto* unifiedFrame = new QFrame(centeredCol_);
    unifiedFrame->setProperty("homeUnifiedPanel", true);
    auto* unifiedLayout = new QVBoxLayout(unifiedFrame);
    unifiedLayout->setContentsMargins(1, 1, 1, 1);
    unifiedLayout->setSpacing(0);

    secondaryGridHost_ = new QWidget(unifiedFrame);
    secondaryGridHost_->setObjectName(QStringLiteral("homeStartList"));
    secondaryGrid_ = new QGridLayout(secondaryGridHost_);
    secondaryGrid_->setContentsMargins(0, 0, 0, 0);
    secondaryGrid_->setHorizontalSpacing(0);
    secondaryGrid_->setVerticalSpacing(0);
    const int secIndices[] = {2, 4, 5, 6, 7, 9, 10, 11};
    for (int idx : secIndices) {
        auto* tile = new SecondaryWorkflowTile(kWorkflows[idx], secondaryGridHost_);
        const QString wfId = QString::fromLatin1(kWorkflows[idx].id);
        connect(tile, &QAbstractButton::clicked, this, [this, wfId]() { activateWorkflow(wfId); });
        secondaryTiles_.append(tile);
    }
    unifiedLayout->addWidget(secondaryGridHost_);
    secSection->addWidget(unifiedFrame);
    col->addLayout(secSection);

    // Selected session detail card
    detailCard_ = new HomeSessionDetailCard(centeredCol_);
    connect(detailCard_, &HomeSessionDetailCard::openRequested, this, [this](const QString& g, int s) {
        if (workspace_) workspace_->openHomeSession(g, s);
    });
    connect(detailCard_, &HomeSessionDetailCard::editRequested, this, [this](const QString& g, int s) {
        if (workspace_) workspace_->editHomeSession(g, s);
    });
    connect(detailCard_, &HomeSessionDetailCard::renameRequested, this, [this](int s, const QString& t) {
        if (workspace_) workspace_->renameHomeSession(s, t);
    });
    connect(detailCard_, &HomeSessionDetailCard::lockRequested, this, [this](int s, bool locked) {
        if (workspace_) workspace_->lockHome(s, locked);
    });
    connect(detailCard_, &HomeSessionDetailCard::inheritRulesToggled, this, [this](int s, bool inh) {
        if (workspace_) workspace_->setHomeSessionInheritRules(s, inh);
    });
    connect(detailCard_, &HomeSessionDetailCard::deleteRequested, this, [this](int s) {
        if (workspace_) workspace_->removeHomeSession(s);
    });
    col->addWidget(detailCard_);
    col->addStretch(1);

    canvasHBox->addWidget(centeredCol_, 100);
    canvasHBox->addStretch(1);
    primaryScroll_->setWidget(canvasHost);
    outerRow->addWidget(primaryScroll_, 1);

    auto* findShortcut = new QShortcut(QKeySequence::Find, this);
    findShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(findShortcut, &QShortcut::activated, sessionRail_, &HomeSessionRail::focusSearch);

    if (workspace_) {
        connect(workspace_, &CompareWindow::homeListsChanged, this, [this]() {
            if (!isVisible()) {
                sessionsDirty_ = true;
                return;
            }
            refreshSessions();
        });
        connect(workspace_, &CompareWindow::themeChanged, this, &HomePageWidget::applyTheme);
    }

    rebuildGridsForWidth(900);
    sessionsDirty_ = true;
    applyTheme();
}

int HomePageWidget::workflowCount() const { return static_cast<int>(std::size(kWorkflows)); }

void HomePageWidget::rebuildGridsForWidth(int contentWidth)
{
    const int primaryCols = (contentWidth >= 580) ? 4 : 2;
    if (primaryCols != lastPrimaryCols_ && primaryGrid_) {
        lastPrimaryCols_ = primaryCols;
        for (int i = 0; i < primaryCards_.size(); ++i) {
            primaryGrid_->removeWidget(primaryCards_.at(i));
        }
        for (int i = 0; i < primaryCards_.size(); ++i) {
            primaryGrid_->addWidget(primaryCards_.at(i), i / primaryCols, i % primaryCols);
        }
    }

    const int secCols = (contentWidth >= 580) ? 4 : ((contentWidth >= 440) ? 3 : 2);
    if (secCols != lastSecondaryCols_ && secondaryGrid_) {
        lastSecondaryCols_ = secCols;
        for (int i = 0; i < secondaryTiles_.size(); ++i) {
            secondaryGrid_->removeWidget(secondaryTiles_.at(i));
        }
        const int total = secondaryTiles_.size();
        for (int i = 0; i < total; ++i) {
            auto* tile = static_cast<SecondaryWorkflowTile*>(secondaryTiles_.at(i));
            tile->setEdgeFlags((i % secCols) == (secCols - 1), i >= (total - secCols));
            secondaryGrid_->addWidget(tile, i / secCols, i % secCols);
        }
    }
}

