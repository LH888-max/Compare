#include "workflowux.h"
#include "apptheme.h"
#include "settingsstore.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QLineEdit>
#include <QPointer>
#include <QStyleOptionTab>
#include <QStylePainter>
#include <QTabBar>
#include <QTimer>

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

void setDelayedBusyVisible(QWidget* indicator, bool running, int delayMs)
{
    if (!indicator) {
        return;
    }
    auto* ctrl = indicator->findChild<DelayedBusyController*>(
        QStringLiteral("bfcDelayedBusyController"), Qt::FindDirectChildrenOnly);
    if (!ctrl) {
        ctrl = new DelayedBusyController(indicator, delayMs);
        ctrl->setObjectName(QStringLiteral("bfcDelayedBusyController"));
    }
    if (running) {
        QPointer<QWidget> target(indicator);
        ctrl->start([target](bool visible) {
            if (target) {
                target->setVisible(visible);
            }
        });
    } else {
        ctrl->stop();
        indicator->setVisible(false);
    }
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
    tabs->addTab(title);
    tabs->setTabToolTip(0, QString::fromUtf8("当前会话标签"));
    tabs->setAccessibleName(QString::fromUtf8("当前会话"));
    return tabs;
}

} // namespace workflowux
