#include "workflowux.h"
#include "apptheme.h"
#include "apptheme_tokens.h"
#include "responsivecommandbar.h"
#include "settingsstore.h"
#include "i18n.h"

#include <QAbstractButton>
#include <QAction>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHeaderView>
#include <QKeySequence>
#include <QLineEdit>
#include <QMenu>
#include <QPointer>
#include <QProcess>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyleOptionTab>
#include <QStylePainter>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QUrl>

#include <memory>

namespace workflowux {

namespace {

QString dialogDirKey(const QString& workflowKey)
{
    const QString cleaned = workflowKey.trimmed().isEmpty()
        ? QStringLiteral("global")
        : workflowKey.trimmed();
    return QStringLiteral("dialogDirs/") + cleaned;
}

QString existingDirForPath(const QString& rawPath)
{
    const QString normalized = normalizePathInput(rawPath);
    if (normalized.isEmpty()) {
        return QString();
    }
    const QFileInfo info(normalized);
    if (info.exists()) {
        return info.isDir() ? info.absoluteFilePath() : info.absolutePath();
    }
    const QDir parentDir = info.dir();
    if (parentDir.exists()) {
        return parentDir.absolutePath();
    }
    return QString();
}

} // namespace

QString normalizePathInput(const QString& raw)
{
    QString s = raw.trimmed();
    while (s.size() >= 2) {
        const QChar first = s.front();
        const QChar last = s.back();
        if ((first == QLatin1Char('"') && last == QLatin1Char('"'))
            || (first == QLatin1Char('\'') && last == QLatin1Char('\''))) {
            s = s.mid(1, s.size() - 2).trimmed();
        } else {
            break;
        }
    }
    return s;
}

void installPathInputNormalizer(QLineEdit* edit)
{
    if (!edit || edit->property("bfcPathNormalizerInstalled").toBool()) {
        return;
    }
    edit->setProperty("bfcPathNormalizerInstalled", true);
    QPointer<QLineEdit> safeEdit(edit);

    const auto stripQuotesIfWrapped = [safeEdit](const QString& text) {
        if (!safeEdit || safeEdit->property("bfcPathNormalizing").toBool()) {
            return;
        }
        const QString trimmed = text.trimmed();
        if (trimmed.size() < 2) {
            return;
        }
        const QChar first = trimmed.front();
        const QChar last = trimmed.back();
        if ((first == QLatin1Char('"') && last == QLatin1Char('"'))
            || (first == QLatin1Char('\'') && last == QLatin1Char('\''))) {
            const QString cleaned = normalizePathInput(trimmed);
            if (cleaned != text) {
                safeEdit->setProperty("bfcPathNormalizing", true);
                safeEdit->setText(cleaned);
                safeEdit->setCursorPosition(cleaned.size());
                safeEdit->setProperty("bfcPathNormalizing", false);
            }
        }
    };

    const auto normalizeOnCommit = [safeEdit]() {
        if (!safeEdit || safeEdit->property("bfcPathNormalizing").toBool()) {
            return;
        }
        const QString current = safeEdit->text();
        const QString cleaned = normalizePathInput(current);
        if (cleaned != current) {
            safeEdit->setProperty("bfcPathNormalizing", true);
            safeEdit->setText(cleaned);
            safeEdit->setProperty("bfcPathNormalizing", false);
        }
    };

    QObject::connect(edit, &QLineEdit::textChanged, edit, stripQuotesIfWrapped);
    QObject::connect(edit, &QLineEdit::editingFinished, edit, normalizeOnCommit);
    QObject::connect(edit, &QLineEdit::returnPressed, edit, normalizeOnCommit);

    if (edit->contextMenuPolicy() == Qt::DefaultContextMenu) {
        edit->setContextMenuPolicy(Qt::CustomContextMenu);
        QObject::connect(edit, &QWidget::customContextMenuRequested, edit, [safeEdit](const QPoint& pos) {
            if (!safeEdit) return;
            QMenu* menu = safeEdit->createStandardContextMenu();
            if (!menu) return;
            menu->setAttribute(Qt::WA_DeleteOnClose);
            const QString targetPath = normalizePathInput(safeEdit->text());
            if (!targetPath.isEmpty() && QFileInfo::exists(targetPath)) {
                menu->addSeparator();
                QAction* revealAct = menu->addAction(i18n::tr("在资源管理器中显示"));
                QObject::connect(revealAct, &QAction::triggered, safeEdit, [targetPath]() {
                    revealInExplorer(targetPath);
                });
            }
            menu->popup(safeEdit->mapToGlobal(pos));
        });
    }
}

void revealInExplorer(const QString& path)
{
    const QString cleaned = normalizePathInput(path);
    if (cleaned.isEmpty()) return;
    const QFileInfo info(cleaned);
    if (!info.exists()) return;
    const QString nativePath = QDir::toNativeSeparators(info.absoluteFilePath());
#ifdef Q_OS_WIN
    if (info.isDir()) {
        QProcess::startDetached(QStringLiteral("explorer.exe"), {nativePath});
    } else {
        QProcess::startDetached(QStringLiteral("explorer.exe"),
                                {QStringLiteral("/select,"), nativePath});
    }
#else
    QDesktopServices::openUrl(QUrl::fromLocalFile(info.isDir() ? info.absoluteFilePath() : info.absolutePath()));
#endif
}

QString escapePlainToolTip(const QString& rawText)
{
    if (rawText.isEmpty()) {
        return QString();
    }
    if (!Qt::mightBeRichText(rawText) && !rawText.contains(QLatin1Char('<'))) {
        return rawText;
    }
    return QStringLiteral("<span style=\"white-space:pre-wrap;\">")
        + rawText.toHtmlEscaped()
        + QStringLiteral("</span>");
}

void showPlainToolTip(const QPoint& globalPos,
                      const QString& rawText,
                      QWidget* widget,
                      const QRect& rect)
{
    if (rawText.isEmpty()) {
        QToolTip::hideText();
        return;
    }
    QToolTip::showText(globalPos, escapePlainToolTip(rawText), widget, rect);
}

void appendShortcutTooltip(QAbstractButton* button, const QKeySequence& seq)
{
    if (!button || seq.isEmpty()) return;
    const QString keyText = seq.toString(QKeySequence::NativeText);
    if (keyText.isEmpty()) return;
    QString base = button->property("bfcBaseToolTip").toString();
    if (base.isEmpty()) {
        base = button->toolTip();
        if (base.isEmpty()) base = button->text().remove(QLatin1Char('&'));
        button->setProperty("bfcBaseToolTip", base);
    }
    if (base.contains(keyText, Qt::CaseInsensitive)) return;
    button->setToolTip(QStringLiteral("%1 (%2)").arg(base, keyText));
}

void persistSplitter(QSplitter* splitter, const QString& settingsKey)
{
    if (!splitter || settingsKey.isEmpty() || splitter->property("bfcSplitterPersisted").toBool()) return;
    splitter->setProperty("bfcSplitterPersisted", true);
    const QString fullKey = QStringLiteral("layout/splitters/") + settingsKey;
    const QString saved = settingsstore::readCachedValue(fullKey, QString()).toString();
    if (!saved.isEmpty()) {
        const QStringList parts = saved.split(QLatin1Char(','), Qt::SkipEmptyParts);
        if (parts.size() == splitter->count()) {
            QList<int> sizes;
            bool allValid = true;
            for (const QString& p : parts) {
                bool ok = false;
                const int v = p.toInt(&ok);
                if (!ok || v <= 0) { allValid = false; break; }
                sizes.append(v);
            }
            if (allValid && sizes.size() == splitter->count()) {
                splitter->setSizes(sizes);
            }
        }
    }
    auto* timer = new QTimer(splitter);
    timer->setSingleShot(true);
    timer->setInterval(300);
    QPointer<QSplitter> safeSplitter(splitter);
    QObject::connect(timer, &QTimer::timeout, splitter, [safeSplitter, fullKey]() {
        if (!safeSplitter) return;
        QStringList parts;
        for (int sz : safeSplitter->sizes()) {
            if (sz <= 0) return;
            parts.append(QString::number(sz));
        }
        if (!parts.isEmpty()) {
            settingsstore::writeCachedValue(fullKey, parts.join(QLatin1Char(',')), false);
        }
    });
    QObject::connect(splitter, &QSplitter::splitterMoved, timer, [timer]() { timer->start(); });
}

void persistHeaderWidths(QHeaderView* header, const QString& settingsKey)
{
    if (!header || settingsKey.isEmpty() || header->property("bfcHeaderPersisted").toBool()) return;
    header->setProperty("bfcHeaderPersisted", true);
    const QString fullKey = QStringLiteral("layout/headers/") + settingsKey;
    const QString saved = settingsstore::readCachedValue(fullKey, QString()).toString();
    if (!saved.isEmpty()) {
        const QStringList parts = saved.split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (int i = 0; i < parts.size() && i < header->count(); ++i) {
            if (header->sectionResizeMode(i) != QHeaderView::Interactive) continue;
            bool ok = false;
            const int w = parts.at(i).toInt(&ok);
            if (ok && w >= 24 && w <= 2400) {
                header->resizeSection(i, w);
            }
        }
    }
    auto* timer = new QTimer(header);
    timer->setSingleShot(true);
    timer->setInterval(300);
    QPointer<QHeaderView> safeHeader(header);
    QObject::connect(timer, &QTimer::timeout, header, [safeHeader, fullKey]() {
        if (!safeHeader || safeHeader->count() <= 0) return;
        QStringList parts;
        parts.reserve(safeHeader->count());
        for (int i = 0; i < safeHeader->count(); ++i) {
            parts.append(QString::number(safeHeader->sectionSize(i)));
        }
        settingsstore::writeCachedValue(fullKey, parts.join(QLatin1Char(',')), false);
    });
    QObject::connect(header, &QHeaderView::sectionResized, timer, [timer](int, int, int) { timer->start(); });
}

void updateReadOnlyLockButton(QToolButton* button, const QString& sideLabel, bool locked)
{
    if (!button) return;
    const bool dark = apptheme::isDark();
    const apptheme::Tokens tk = apptheme::tokens(dark);
    button->setIcon(apptheme::icon(locked ? apptheme::IconId::Lock : apptheme::IconId::Unlock,
                                   locked ? tk.warning : tk.textSecondary));
    button->setText(locked ? i18n::tr("只读") : QString());
    button->setToolButtonStyle(locked ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
    button->setToolTip(locked
        ? i18n::tr("%1已设为只读锁定，防止误修改基线文件（点击解锁）").arg(sideLabel)
        : i18n::tr("点击将%1设为只读锁定，防止误修改或覆盖").arg(sideLabel));
    button->setAccessibleName(locked
        ? i18n::tr("%1只读锁定：已开启").arg(sideLabel)
        : i18n::tr("%1只读锁定：未开启").arg(sideLabel));
}

QToolButton* createReadOnlyLockButton(const QString& sideLabel,
                                      const QString& objectName,
                                      QWidget* parent)
{
    auto* btn = new QToolButton(parent);
    btn->setObjectName(objectName);
    btn->setCheckable(true);
    btn->setChecked(false);
    btn->setAutoRaise(true);
    btn->setProperty("compactAction", true);
    btn->setProperty("bfcThemeAware", true);
    btn->setIconSize(QSize(13, 13));
    btn->setMinimumHeight(24);
    updateReadOnlyLockButton(btn, sideLabel, false);
    QObject::connect(btn, &QToolButton::toggled, btn, [btn, sideLabel](bool checked) {
        updateReadOnlyLockButton(btn, sideLabel, checked);
    });
    return btn;
}

QAction* registerOptionalPanel(QWidget* owner,
                               QWidget* panel,
                               const QString& viewMenuTitle,
                               const QString& settingsKey,
                               bool defaultVisible,
                               QAbstractButton* toggleButton,
                               QAbstractButton* closeButton,
                               std::function<void(bool)> onChanged)
{
    if (!owner || !panel) {
        return nullptr;
    }
    panel->setProperty("bfcOptionalPanel", true);
    panel->setProperty("bfcOptionalPanelDefaultVisible", defaultVisible);
    panel->setProperty("bfcOptionalPanelTitle", viewMenuTitle);

    const bool initialVisible = !settingsKey.trimmed().isEmpty()
        ? settingsstore::readCachedValue(settingsKey.trimmed(), defaultVisible).toBool()
        : defaultVisible;

    auto* action = new QAction(viewMenuTitle, owner);
    action->setCheckable(true);
    action->setChecked(initialVisible);
    action->setProperty("bfcOptionalPanelAction", true);
    if (!panel->objectName().isEmpty()) {
        action->setObjectName(panel->objectName() + QStringLiteral("ToggleAction"));
    }

    panel->setVisible(initialVisible);
    if (toggleButton) {
        toggleButton->setCheckable(true);
        const QSignalBlocker blocker(toggleButton);
        toggleButton->setChecked(initialVisible);
    }

    const QString key = settingsKey.trimmed();
    QPointer<QWidget> panelPtr(panel);
    QPointer<QAction> actionPtr(action);
    QPointer<QAbstractButton> togglePtr(toggleButton);
    auto inApply = std::make_shared<bool>(false);

    auto applyVisible = [panelPtr, actionPtr, togglePtr, key, onChanged = std::move(onChanged), inApply](bool visible) {
        if (*inApply) {
            return;
        }
        *inApply = true;
        if (panelPtr) {
            panelPtr->setVisible(visible);
        }
        if (togglePtr && togglePtr->isChecked() != visible) {
            const QSignalBlocker b(togglePtr);
            togglePtr->setChecked(visible);
        }
        if (!key.isEmpty()) {
            settingsstore::writeCachedValue(key, visible, false);
        }
        if (actionPtr && actionPtr->isChecked() != visible) {
            actionPtr->setChecked(visible);
        }
        *inApply = false;
        if (onChanged) {
            onChanged(visible);
        }
    };

    QObject::connect(action, &QAction::toggled, owner, applyVisible);
    if (toggleButton) {
        QObject::connect(toggleButton, &QAbstractButton::toggled, owner, applyVisible);
    }
    if (closeButton) {
        QObject::connect(closeButton, &QAbstractButton::clicked, owner, [applyVisible]() {
            applyVisible(false);
        });
    }
    return action;
}

void bindReloadCancelSlot(QAbstractButton* reloadButton,
                          QAbstractButton* cancelButton,
                          bool busy,
                          int delayMs)
{
    auto findBar = [](QWidget* w) -> ResponsiveCommandBar* {
        for (QWidget* p = w ? w->parentWidget() : nullptr; p; p = p->parentWidget()) {
            if (auto* candidate = qobject_cast<ResponsiveCommandBar*>(p)) {
                return candidate;
            }
        }
        return nullptr;
    };

    auto applyVisualSwap = [findBar](QAbstractButton* reloadBtn, QAbstractButton* cancelBtn, bool showCancel) {
        ResponsiveCommandBar* bar = nullptr;
        if (cancelBtn) {
            cancelBtn->setProperty("bfcDynamicCancelSlot", true);
            cancelBtn->setProperty("bfcCommandHidden", !showCancel);
            cancelBtn->setVisible(showCancel);
            bar = findBar(cancelBtn);
        }
        if (reloadBtn) {
            reloadBtn->setProperty("bfcCommandHidden", showCancel);
            reloadBtn->setVisible(!showCancel);
            if (!bar) {
                bar = findBar(reloadBtn);
            }
        }
        if (bar) {
            bar->refreshLayout();
        }
    };

    QObject* timerOwner = cancelButton ? static_cast<QObject*>(cancelButton)
                                       : static_cast<QObject*>(reloadButton);
    QTimer* swapTimer = timerOwner
        ? timerOwner->findChild<QTimer*>(QStringLiteral("bfcReloadCancelSwapTimer"), Qt::FindDirectChildrenOnly)
        : nullptr;

    if (cancelButton) {
        cancelButton->setProperty("bfcDynamicCancelSlot", true);
        cancelButton->setEnabled(busy);
    }

    if (!busy) {
        if (swapTimer) {
            swapTimer->stop();
        }
        applyVisualSwap(reloadButton, cancelButton, false);
        return;
    }

    if (delayMs <= 0 || !timerOwner) {
        if (swapTimer) {
            swapTimer->stop();
        }
        applyVisualSwap(reloadButton, cancelButton, true);
        return;
    }

    // Keep Reload visible for fast <delayMs tasks (zero toolbar flicker), flip to Cancel if busy persists.
    if (!swapTimer) {
        swapTimer = new QTimer(timerOwner);
        swapTimer->setObjectName(QStringLiteral("bfcReloadCancelSwapTimer"));
        swapTimer->setSingleShot(true);
    }
    swapTimer->disconnect();
    QPointer<QAbstractButton> reloadPtr(reloadButton);
    QPointer<QAbstractButton> cancelPtr(cancelButton);
    QObject::connect(swapTimer, &QTimer::timeout, timerOwner, [reloadPtr, cancelPtr, applyVisualSwap]() {
        if (cancelPtr && cancelPtr->isEnabled()) {
            applyVisualSwap(reloadPtr, cancelPtr, true);
        }
    });
    if (!cancelButton || !cancelButton->isVisible()) {
        swapTimer->start(delayMs);
    }
}

QString elidePathMiddle(const QString& path, const QFontMetrics& fm, int maxWidth)
{
    if (path.isEmpty() || maxWidth <= 0) {
        return path;
    }
    if (fm.horizontalAdvance(path) <= maxWidth) {
        return path;
    }
    const int sepIdx = (std::max)(path.lastIndexOf(QLatin1Char('/')), path.lastIndexOf(QLatin1Char('\\')));
    if (sepIdx > 0 && sepIdx + 1 < path.size()) {
        const QChar sep = path.at(sepIdx);
        const QString tail = QString(QChar(0x2026)) + sep + path.mid(sepIdx + 1);
        const int tailW = fm.horizontalAdvance(tail);
        if (tailW < maxWidth) {
            const QString prefix = path.left(sepIdx);
            const QString keptPrefix = fm.elidedText(prefix, Qt::ElideRight, maxWidth - tailW);
            QString candidate = keptPrefix;
            if (candidate.endsWith(QChar(0x2026))) {
                candidate.chop(1);
            }
            candidate += tail;
            if (fm.horizontalAdvance(candidate) <= maxWidth) {
                return candidate;
            }
        }
    }
    return fm.elidedText(path, Qt::ElideMiddle, maxWidth);
}

QString smartDialogDir(const QString& currentPath,
                       const QString& otherPath,
                       const QString& workflowKey)
{
    if (const QString d = existingDirForPath(currentPath); !d.isEmpty()) {
        return d;
    }
    if (const QString d = existingDirForPath(otherPath); !d.isEmpty()) {
        return d;
    }
    const QString remembered = settingsstore::readCachedValue(dialogDirKey(workflowKey)).toString().trimmed();
    if (!remembered.isEmpty() && QFileInfo::exists(remembered)) {
        return remembered;
    }
    const QString globalRemembered = settingsstore::readCachedValue(dialogDirKey(QString())).toString().trimmed();
    if (!globalRemembered.isEmpty() && QFileInfo::exists(globalRemembered)) {
        return globalRemembered;
    }
    return QDir::homePath();
}

void rememberDialogDir(const QString& workflowKey, const QString& selectedPath)
{
    const QString dir = existingDirForPath(selectedPath);
    if (dir.isEmpty()) {
        return;
    }
    settingsstore::writeCachedValue(dialogDirKey(workflowKey), dir, false);
    settingsstore::writeCachedValue(dialogDirKey(QString()), dir, false);
}

QString browseOpenFile(QWidget* parent,
                       const QString& title,
                       const QString& currentPath,
                       const QString& otherPath,
                       const QString& workflowKey,
                       const QString& filter)
{
    const QString startDir = smartDialogDir(currentPath, otherPath, workflowKey);
    const QString chosen = QFileDialog::getOpenFileName(parent, title, startDir, filter);
    if (!chosen.isEmpty()) {
        rememberDialogDir(workflowKey, chosen);
    }
    return chosen;
}

QString browseExistingDirectory(QWidget* parent,
                                const QString& title,
                                const QString& currentPath,
                                const QString& otherPath,
                                const QString& workflowKey)
{
    const QString startDir = smartDialogDir(currentPath, otherPath, workflowKey);
    const QString chosen = QFileDialog::getExistingDirectory(parent, title, startDir);
    if (!chosen.isEmpty()) {
        rememberDialogDir(workflowKey, chosen);
    }
    return chosen;
}

DelayedBusyController::DelayedBusyController(QObject* parent, int delayMs)
    : QObject(parent),
      timer_(new QTimer(this)),
      delayMs_(qMax(0, delayMs))
{
    timer_->setSingleShot(true);
    timer_->setInterval(delayMs_);
    connect(timer_, &QTimer::timeout, this, [this]() {
        if (!active_ || busyVisible_) {
            return;
        }
        busyVisible_ = true;
        if (callback_) {
            callback_(true);
        }
    });
}

void DelayedBusyController::start(std::function<void(bool)> onBusyVisibilityChanged)
{
    callback_ = std::move(onBusyVisibilityChanged);
    active_ = true;
    busyVisible_ = false;
    if (delayMs_ == 0) {
        busyVisible_ = true;
        if (callback_) {
            callback_(true);
        }
        return;
    }
    timer_->start(delayMs_);
}

void DelayedBusyController::stop()
{
    active_ = false;
    if (timer_) {
        timer_->stop();
    }
    if (busyVisible_) {
        busyVisible_ = false;
        if (callback_) {
            callback_(false);
        }
    }
}

namespace {

class SessionTabBar final : public QTabBar {
public:
    explicit SessionTabBar(QWidget* parent = nullptr)
        : QTabBar(parent)
    {
        setElideMode(Qt::ElideRight);
        setUsesScrollButtons(true);
    }

    QSize sizeHint() const override
    {
        return count() == 0 ? QSize(0, 32) : QTabBar::sizeHint();
    }

    QSize minimumSizeHint() const override
    {
        return count() == 0 ? QSize(0, 32) : QTabBar::minimumSizeHint();
    }

protected:
    void tabInserted(int index) override { QTabBar::tabInserted(index); updateGeometry(); }
    void tabRemoved(int index) override { QTabBar::tabRemoved(index); updateGeometry(); }

    QSize tabSizeHint(int index) const override
    {
        QSize sz = QTabBar::tabSizeHint(index);
        if (index >= 0 && index < count()) {
            QFont boldFont = font();
            boldFont.setWeight(QFont::DemiBold);
            const int iconW = tabIcon(index).isNull() ? 0 : (iconSize().width() + 6);
            const int rightWidgetW = tabButton(index, QTabBar::RightSide) ? 26 : 0;
            const int boldW = QFontMetrics(boldFont).horizontalAdvance(tabText(index));
            const int needed = qBound(112, boldW + 30 + iconW + rightWidgetW, 340);
            sz.setWidth(qBound(112, qMax(sz.width() + 12, needed), 340));
        }
        return sz;
    }

    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QStylePainter painter(this);
        for (int i = 0; i < count(); ++i) {
            QStyleOptionTab opt;
            initStyleOption(&opt, i);
            const QString fullText = opt.text;
            const QIcon icon = opt.icon;
            opt.text.clear();
            opt.icon = QIcon();
            painter.drawControl(QStyle::CE_TabBarTabShape, opt);

            const bool selected = (i == currentIndex());
            QFont textFont = font();
            if (selected) textFont.setWeight(QFont::DemiBold);
            painter.setFont(textFont);

            const QRect r = opt.rect;
            int left = r.left() + 14;
            int right = r.right() - 10;
            if (QWidget* rb = tabButton(i, QTabBar::RightSide)) {
                right = qMin(right, rb->geometry().left() - 4);
            }
            if (!icon.isNull()) {
                const QSize isz = iconSize().isValid() ? iconSize() : QSize(14, 14);
                const QRect iconRect(left, r.center().y() - isz.height() / 2 + 1, isz.width(), isz.height());
                icon.paint(&painter, iconRect, Qt::AlignCenter,
                           isEnabled() ? QIcon::Normal : QIcon::Disabled);
                left += isz.width() + 6;
            }
            if (right > left) {
                const QRect textRect(left, r.top(), right - left, r.height());
                const QString elided = QFontMetrics(textFont).elidedText(
                    fullText, Qt::ElideRight, textRect.width());
                const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
                const bool hovered = (opt.state & QStyle::State_MouseOver) != 0;
                painter.setPen((selected || hovered) ? tk.textPrimary : tk.textSecondary);
                painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, elided);
            }
        }
    }
};

} // namespace

QTabBar* createTitle(QWidget* parent, const QString& title)
{
    auto* tabs = new SessionTabBar(parent);
    tabs->setObjectName(QStringLiteral("sessionTabs"));
    tabs->setDocumentMode(true);
    tabs->setDrawBase(false);
    tabs->setExpanding(false);
    tabs->setTabsClosable(false);
    if (!title.isEmpty()) {
        tabs->addTab(title);
        tabs->setTabToolTip(0, i18n::tr("当前会话标签"));
    }
    tabs->setAccessibleName(i18n::tr("当前会话"));
    return tabs;
}

} // namespace workflowux
