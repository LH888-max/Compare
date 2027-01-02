#include "externalchangebanner.h"

#include "apptheme.h"
#include "i18n.h"

#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSet>

namespace {

bool isLocalWatchablePath(const QString& rawPath)
{
    const QString trimmed = rawPath.trimmed();
    if (trimmed.isEmpty()) return false;
    const QFileInfo info(trimmed);
    return info.exists() && (info.isFile() || info.isDir());
}

} // namespace

bool ExternalChangeBanner::FileStamp::operator==(const FileStamp& other) const
{
    return QString::compare(path, other.path, Qt::CaseInsensitive) == 0
        && exists == other.exists
        && isDir == other.isDir
        && size == other.size
        && mtimeMs == other.mtimeMs;
}

ExternalChangeBanner::ExternalChangeBanner(QWidget* parent)
    : QFrame(parent),
      iconLabel_(new QLabel(this)),
      messageLabel_(new QLabel(this)),
      reloadButton_(new QPushButton(i18n::tr("重新加载"), this)),
      dismissButton_(new QPushButton(i18n::tr("忽略"), this))
{
    setObjectName(QStringLiteral("externalChangeBanner"));
    setProperty("externalChangeBanner", true);
    setProperty("bfcThemeAware", true);
    setFixedHeight(32);

    iconLabel_->setFixedSize(16, 16);
    iconLabel_->setPixmap(apptheme::icon(apptheme::IconId::Reload, apptheme::tokens(apptheme::isDark()).textPrimary).pixmap(14, 14));

    messageLabel_->setObjectName(QStringLiteral("externalChangeMessage"));
    messageLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

    reloadButton_->setObjectName(QStringLiteral("externalChangeReloadButton"));
    reloadButton_->setProperty("compactAction", true);
    dismissButton_->setObjectName(QStringLiteral("externalChangeDismissButton"));
    dismissButton_->setProperty("compactAction", true);

    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(12, 3, 10, 3);
    lay->setSpacing(8);
    lay->addWidget(iconLabel_);
    lay->addWidget(messageLabel_, 1);
    lay->addWidget(reloadButton_);
    lay->addWidget(dismissButton_);

    connect(reloadButton_, &QPushButton::clicked, this, [this]() {
        const QString sid = displayedSessionId_;
        hide();
        displayedSessionId_.clear();
        displayedChangedStamps_.clear();
        if (!sid.isEmpty()) emit reloadRequested(sid);
    });
    connect(dismissButton_, &QPushButton::clicked, this, &ExternalChangeBanner::dismissCurrent);
    hide();
}

void ExternalChangeBanner::changeEvent(QEvent* event)
{
    QFrame::changeEvent(event);
    if (event && (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)) {
        if (iconLabel_) {
            iconLabel_->setPixmap(
                apptheme::icon(apptheme::IconId::Reload, apptheme::tokens(apptheme::isDark()).textPrimary).pixmap(14, 14));
        }
    }
}

QVector<ExternalChangeBanner::FileStamp> ExternalChangeBanner::captureStamps(const QStringList& paths)
{
    QVector<FileStamp> out;
    QSet<QString> seen;
    for (const QString& raw : paths) {
        const QString clean = QDir::cleanPath(raw.trimmed());
        if (clean.isEmpty()) continue;
        const QString key = clean.toCaseFolded();
        if (seen.contains(key)) continue;
        seen.insert(key);
        const QFileInfo info(clean);
        FileStamp st;
        st.path = clean;
        st.isDir = info.exists() && info.isDir();
        st.exists = info.exists() && (info.isFile() || info.isDir());
        st.size = (st.exists && !st.isDir) ? info.size() : -1;
        st.mtimeMs = st.exists ? info.lastModified().toMSecsSinceEpoch() : 0;
        out.append(st);
    }
    return out;
}

void ExternalChangeBanner::recordSnapshot(const QString& sessionId, const QStringList& paths)
{
    if (sessionId.isEmpty()) return;
    QStringList existingPaths;
    for (const QString& p : paths) {
        if (isLocalWatchablePath(p)) existingPaths.append(p);
    }
    if (existingPaths.isEmpty()) {
        baselines_.remove(sessionId);
        dismissed_.remove(sessionId);
        if (displayedSessionId_ == sessionId) {
            hide();
            displayedSessionId_.clear();
            displayedChangedStamps_.clear();
        }
        return;
    }
    baselines_.insert(sessionId, captureStamps(existingPaths));
    dismissed_.remove(sessionId);
    if (displayedSessionId_ == sessionId) {
        hide();
        displayedSessionId_.clear();
        displayedChangedStamps_.clear();
    }
}

bool ExternalChangeBanner::hasActualFileChanges(const QString& sessionId) const
{
    if (sessionId.isEmpty() || !baselines_.contains(sessionId)) return false;
    const QVector<FileStamp> base = baselines_.value(sessionId);
    if (base.isEmpty()) return false;
    QStringList trackedPaths;
    for (const FileStamp& b : base) trackedPaths.append(b.path);
    const QVector<FileStamp> now = captureStamps(trackedPaths);
    if (now.size() != base.size()) return false;
    for (int i = 0; i < base.size(); ++i) {
        if (!base.at(i).isDir && !(base.at(i) == now.at(i))) {
            return true;
        }
    }
    return false;
}

bool ExternalChangeBanner::checkSession(const QString& sessionId,
                                        const QStringList& currentPaths,
                                        bool hasUnsavedEdits)
{
    if (sessionId.isEmpty() || !baselines_.contains(sessionId)) {
        if (displayedSessionId_ == sessionId) hide();
        return false;
    }
    const QVector<FileStamp> base = baselines_.value(sessionId);
    if (base.isEmpty()) return false;

    QStringList trackedPaths;
    for (const FileStamp& b : base) trackedPaths.append(b.path);
    const QVector<FileStamp> now = captureStamps(trackedPaths);
    if (now.size() != base.size()) return false;

    QStringList changedNames;
    bool leftChanged = false;
    bool rightChanged = false;
    bool allDirs = true;
    for (int i = 0; i < base.size(); ++i) {
        if (base.at(i).isDir) continue;
        if (!(base.at(i) == now.at(i))) {
            allDirs = false;
            if (i == 0) leftChanged = true;
            else if (i == 1) rightChanged = true;
            const QString name = QFileInfo(base.at(i).path).fileName();
            changedNames.append(name.isEmpty() ? base.at(i).path : name);
        }
    }
    Q_UNUSED(currentPaths);
    Q_UNUSED(allDirs);
    if (changedNames.isEmpty()) {
        if (displayedSessionId_ == sessionId && !displayedChangedStamps_.isEmpty()) {
            hide();
            displayedSessionId_.clear();
            displayedChangedStamps_.clear();
        }
        return false;
    }
    if (dismissed_.value(sessionId) == now) {
        return false;
    }

    const QString sep = i18n::isEnglish() ? QStringLiteral(", ") : QString::fromUtf8("、");
    QString msg;
    if (leftChanged && rightChanged && changedNames.size() == 2) {
        if (QString::compare(changedNames.at(0), changedNames.at(1), Qt::CaseInsensitive) == 0) {
            msg = i18n::tr("左右两侧文件均已在外部被修改：%1").arg(changedNames.first());
        } else {
            msg = i18n::tr("左右两侧文件均已在外部被修改：%1").arg(changedNames.join(sep));
        }
    } else if (changedNames.size() == 1 && base.size() >= 2 && (leftChanged || rightChanged)) {
        msg = leftChanged
            ? i18n::tr("左侧文件已在外部被修改：%1").arg(changedNames.first())
            : i18n::tr("右侧文件已在外部被修改：%1").arg(changedNames.first());
    } else {
        msg = changedNames.size() == 1
            ? i18n::tr("文件已在外部被修改：%1").arg(changedNames.first())
            : i18n::tr("%1 个文件已在外部被修改：%2").arg(changedNames.size()).arg(changedNames.join(sep));
    }
    if (hasUnsavedEdits) {
        msg += i18n::tr("（当前存在未保存修改，重新加载前会先确认）");
    }
    iconLabel_->setPixmap(
        apptheme::icon(apptheme::IconId::Reload, apptheme::tokens(apptheme::isDark()).textPrimary).pixmap(14, 14));
    messageLabel_->setText(msg);
    messageLabel_->setToolTip(msg);
    displayedSessionId_ = sessionId;
    displayedChangedStamps_ = now;
    show();
    return true;
}

bool ExternalChangeBanner::notifyLiveChanges(const QString& sessionId,
                                             const QStringList& changedPaths,
                                             bool hasUnsavedEdits)
{
    if (sessionId.isEmpty() || changedPaths.isEmpty()) return false;
    const QVector<FileStamp> base = baselines_.value(sessionId);
    bool leftChanged = false;
    bool rightChanged = false;
    QStringList names;
    bool hasDir = false;
    bool hasFile = false;
    QSet<QString> seen;
    for (const QString& raw : changedPaths) {
        const QString clean = QDir::cleanPath(raw.trimmed());
        if (base.size() >= 1 && QString::compare(clean, base.at(0).path, Qt::CaseInsensitive) == 0) {
            leftChanged = true;
        }
        if (base.size() >= 2 && QString::compare(clean, base.at(1).path, Qt::CaseInsensitive) == 0) {
            rightChanged = true;
        }
        const QFileInfo info(raw);
        if (info.exists() && info.isDir()) hasDir = true;
        else hasFile = true;
        const QString name = info.fileName().isEmpty() ? raw : info.fileName();
        const QString key = name.toCaseFolded();
        if (!seen.contains(key)) {
            seen.insert(key);
            names.append(name);
        }
    }
    if (names.isEmpty()) return false;
    QStringList trackedPaths;
    if (!base.isEmpty()) {
        for (const FileStamp& b : base) trackedPaths.append(b.path);
    } else {
        trackedPaths = changedPaths;
    }
    const QVector<FileStamp> liveStamps = captureStamps(trackedPaths);
    if (!liveStamps.isEmpty() && dismissed_.value(sessionId) == liveStamps) {
        return false;
    }
    const QString sep = i18n::isEnglish() ? QStringLiteral(", ") : QString::fromUtf8("、");
    QString msg;
    if (hasDir && !hasFile) {
        if (leftChanged && rightChanged) {
            msg = i18n::tr("左右两侧文件夹内容已发生外部变化：%1").arg(names.join(sep));
        } else if (base.size() >= 2 && (leftChanged || rightChanged)) {
            msg = leftChanged
                ? i18n::tr("左侧文件夹内容已发生外部变化：%1").arg(names.join(sep))
                : i18n::tr("右侧文件夹内容已发生外部变化：%1").arg(names.join(sep));
        } else {
            msg = names.size() == 1
                ? i18n::tr("文件夹内容已发生外部变化：%1").arg(names.first())
                : i18n::tr("%1 个文件夹内容已发生外部变化：%2").arg(names.size()).arg(names.join(sep));
        }
    } else {
        if (leftChanged && rightChanged) {
            msg = i18n::tr("左右两侧文件均已在外部被修改：%1").arg(names.join(sep));
        } else if (base.size() >= 2 && (leftChanged || rightChanged)) {
            msg = leftChanged
                ? i18n::tr("左侧文件已在外部被修改：%1").arg(names.join(sep))
                : i18n::tr("右侧文件已在外部被修改：%1").arg(names.join(sep));
        } else {
            msg = names.size() == 1
                ? i18n::tr("文件已在外部被修改：%1").arg(names.first())
                : i18n::tr("%1 个文件已在外部被修改：%2").arg(names.size()).arg(names.join(sep));
        }
    }
    if (hasUnsavedEdits) {
        msg += i18n::tr("（当前存在未保存修改，重新加载前会先确认）");
    }
    iconLabel_->setPixmap(
        apptheme::icon(apptheme::IconId::Reload, apptheme::tokens(apptheme::isDark()).textPrimary).pixmap(14, 14));
    messageLabel_->setText(msg);
    messageLabel_->setToolTip(msg);
    displayedSessionId_ = sessionId;
    displayedChangedStamps_ = liveStamps;
    show();
    return true;
}

void ExternalChangeBanner::clearSession(const QString& sessionId)
{
    baselines_.remove(sessionId);
    dismissed_.remove(sessionId);
    if (displayedSessionId_ == sessionId) {
        hide();
        displayedSessionId_.clear();
        displayedChangedStamps_.clear();
    }
}

void ExternalChangeBanner::clearAll()
{
    baselines_.clear();
    dismissed_.clear();
    displayedSessionId_.clear();
    displayedChangedStamps_.clear();
    hide();
}

void ExternalChangeBanner::hideForSessionSwitch(const QString& activeSessionId)
{
    if (displayedSessionId_ != activeSessionId) {
        hide();
    }
}

void ExternalChangeBanner::dismissCurrent()
{
    if (!displayedSessionId_.isEmpty() && !displayedChangedStamps_.isEmpty()) {
        dismissed_.insert(displayedSessionId_, displayedChangedStamps_);
    }
    hide();
}
