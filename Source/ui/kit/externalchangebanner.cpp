#include "externalchangebanner.h"

#include "apptheme.h"

#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSet>

namespace {

bool isLocalRegularFilePath(const QString& rawPath)
{
    const QString trimmed = rawPath.trimmed();
    if (trimmed.isEmpty()) return false;
    if (trimmed.contains(QLatin1Char('#')) || trimmed.contains(QLatin1Char('!'))) return false;
    const QFileInfo info(trimmed);
    return info.exists() && info.isFile();
}

} // namespace

bool ExternalChangeBanner::FileStamp::operator==(const FileStamp& other) const
{
    return QString::compare(path, other.path, Qt::CaseInsensitive) == 0
        && exists == other.exists
        && size == other.size
        && mtimeMs == other.mtimeMs;
}

ExternalChangeBanner::ExternalChangeBanner(QWidget* parent)
    : QFrame(parent),
      iconLabel_(new QLabel(this)),
      messageLabel_(new QLabel(this)),
      reloadButton_(new QPushButton(QString::fromUtf8("重新加载"), this)),
      dismissButton_(new QPushButton(QString::fromUtf8("忽略"), this))
{
    setObjectName(QStringLiteral("externalChangeBanner"));
    setProperty("externalChangeBanner", true);
    setFixedHeight(32);

    iconLabel_->setFixedSize(16, 16);
    iconLabel_->setPixmap(apptheme::icon(apptheme::IconId::Reload).pixmap(14, 14));

    messageLabel_->setObjectName(QStringLiteral("externalChangeMessage"));
    messageLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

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

QVector<ExternalChangeBanner::FileStamp> ExternalChangeBanner::captureStamps(const QStringList& paths)
{
    QVector<FileStamp> out;
    QSet<QString> seen;
    for (const QString& raw : paths) {
        const QString clean = QDir::cleanPath(raw.trimmed());
        if (clean.isEmpty()) continue;
        if (clean.contains(QLatin1Char('#')) || clean.contains(QLatin1Char('!'))) continue;
        const QString key = clean.toCaseFolded();
        if (seen.contains(key)) continue;
        seen.insert(key);
        const QFileInfo info(clean);
        if (info.exists() && info.isDir()) continue;
        FileStamp st;
        st.path = clean;
        st.exists = info.exists() && info.isFile();
        st.size = st.exists ? info.size() : -1;
        st.mtimeMs = st.exists ? info.lastModified().toMSecsSinceEpoch() : 0;
        out.append(st);
    }
    return out;
}

void ExternalChangeBanner::recordSnapshot(const QString& sessionId, const QStringList& paths)
{
    if (sessionId.isEmpty()) return;
    QStringList existingFiles;
    for (const QString& p : paths) {
        if (isLocalRegularFilePath(p)) existingFiles.append(p);
    }
    if (existingFiles.isEmpty()) {
        baselines_.remove(sessionId);
        dismissed_.remove(sessionId);
        if (displayedSessionId_ == sessionId) {
            hide();
            displayedSessionId_.clear();
            displayedChangedStamps_.clear();
        }
        return;
    }
    baselines_.insert(sessionId, captureStamps(existingFiles));
    dismissed_.remove(sessionId);
    if (displayedSessionId_ == sessionId) {
        hide();
        displayedSessionId_.clear();
        displayedChangedStamps_.clear();
    }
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
    for (int i = 0; i < base.size(); ++i) {
        if (!(base.at(i) == now.at(i))) {
            const QString name = QFileInfo(base.at(i).path).fileName();
            changedNames.append(name.isEmpty() ? base.at(i).path : name);
        }
    }
    Q_UNUSED(currentPaths);
    if (changedNames.isEmpty()) {
        if (displayedSessionId_ == sessionId) {
            hide();
            displayedSessionId_.clear();
            displayedChangedStamps_.clear();
        }
        return false;
    }
    if (dismissed_.value(sessionId) == now) {
        return false;
    }

    QString msg = changedNames.size() == 1
        ? QString::fromUtf8("文件已在外部被修改：%1").arg(changedNames.first())
        : QString::fromUtf8("%1 个文件已在外部被修改：%2")
              .arg(changedNames.size())
              .arg(changedNames.join(QString::fromUtf8("、")));
    if (hasUnsavedEdits) {
        msg += QString::fromUtf8("（当前存在未保存修改，重新加载前会先确认）");
    }
    iconLabel_->setPixmap(apptheme::icon(apptheme::IconId::Reload).pixmap(14, 14));
    messageLabel_->setText(msg);
    displayedSessionId_ = sessionId;
    displayedChangedStamps_ = now;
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
