#include "tabsessionstore.h"

#include "asynctaskhost.h"
#include "atomicdocumentwriter.h"
#include "comparesession.h"
#include "iworkflowpage.h"
#include "scriptengine.h"
#include "sessionfoldertree.h"
#include "settingsstore.h"
#include "workflowfactory.h"
#include "i18n.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QPointer>
#include <QSet>
#include <QStackedWidget>
#include <QUuid>
#include <QWidget>
#include <memory>

namespace {


QString compactPathName(const QString& path)
{
    const QFileInfo info(path);
    const QString name = info.fileName();
    return name.isEmpty() ? QDir::toNativeSeparators(path) : name;
}

IWorkflowPage* contractOf(QWidget* page)
{
    return page ? dynamic_cast<IWorkflowPage*>(page) : nullptr;
}

} // namespace

TabSessionStore::TabSessionStore(QObject* parent)
    : QObject(parent),
      metaPrefetchHost_(new comparetask::AsyncTaskHost(this))
{
}

int TabSessionStore::sessionIndex(const QString& sessionId) const
{
    for (int index = 0; index < sessions_.size(); ++index) {
        if (sessions_.at(index).sessionId == sessionId) {
            return index;
        }
    }
    return -1;
}

int TabSessionStore::activeSessionIndex() const
{
    return sessionIndex(activeSessionId_);
}

int TabSessionStore::childIndex(const QString& parentId, const QString& relPath) const
{
    if (parentId.isEmpty() || relPath.isEmpty()) {
        return -1;
    }
    const QString normRel = QDir::fromNativeSeparators(relPath.trimmed());
    for (int i = 0; i < sessions_.size(); ++i) {
        const OpenSession& s = sessions_.at(i);
        if (s.parentId == parentId
            && QString::compare(QDir::fromNativeSeparators(s.relPath),
                                normRel, Qt::CaseInsensitive) == 0) {
            return i;
        }
    }
    return -1;
}

QString TabSessionStore::findSessionIdByPage(const QWidget* page) const
{
    if (!page) return {};
    for (const OpenSession& s : sessions_) {
        if (s.page == page) {
            return s.sessionId;
        }
    }
    return {};
}

void TabSessionStore::move(int from, int to)
{
    if (from < 0 || to < 0 || from >= sessions_.size() || to >= sessions_.size() || from == to) {
        return;
    }
    sessions_.move(from, to);
}

void TabSessionStore::clear()
{
    sessions_.clear();
    activeSessionId_.clear();
}

QString TabSessionStore::workflowTitle(const QString& workflowId)
{
    return workflowfactory::workflowTitle(workflowId);
}

QString TabSessionStore::nextSessionTitle(const QString& workflowId) const
{
    const QString base = workflowTitle(workflowId);
    QSet<QString> existingTitles;
    for (const OpenSession& session : sessions_) {
        if (session.workflowId == workflowId) {
            existingTitles.insert(session.title);
        }
    }
    if (!existingTitles.contains(base)) {
        return base;
    }
    for (int number = 2; ; ++number) {
        const QString candidate = base + i18n::tr(" (") + QString::number(number) + i18n::tr(")");
        if (!existingTitles.contains(candidate)) {
            return candidate;
        }
    }
}

QJsonObject TabSessionStore::workflowState(const QString& workflowId, QWidget* page)
{
    Q_UNUSED(workflowId);
    if (const auto* wf = contractOf(page)) {
        return wf->workflowSessionState();
    }
    return {};
}

bool TabSessionStore::applyWorkflowState(const QString& workflowId,
                                         QWidget* page,
                                         const QJsonObject& state,
                                         QString* error)
{
    if (!page) {
        if (error) *error = i18n::tr("无法创建工作区页面：") + workflowId;
        return false;
    }
    auto* wf = contractOf(page);
    if (!wf) {
        if (error) *error = i18n::tr("不支持恢复工作流：") + workflowId;
        return false;
    }
    return wf->restoreWorkflowSessionState(state, error);
}

bool TabSessionStore::taskRunning(const OpenSession& session)
{
    return session.contract && session.contract->isBusy();
}

bool TabSessionStore::pageHasUnsavedEdits(const OpenSession& session)
{
    return session.contract && session.contract->hasUnsavedChanges();
}

bool TabSessionStore::isReadOnlyWorkflow(const QString& workflowId)
{
    return workflowId == QLatin1String(workflowid::kImage)
        || workflowId == QLatin1String(workflowid::kExecutable)
        || workflowId == QLatin1String(workflowid::kMedia)
        || workflowId == QLatin1String(workflowid::kRegistry);
}

bool TabSessionStore::hasBlockingParamDirty(const OpenSession& session)
{
    // Unmodified temporary read-only viewer tabs (no saved session file) close silently without extra prompts.
    if (session.savedPath.isEmpty() && isReadOnlyWorkflow(session.workflowId)) return false;
    return session.trackParamDirty && session.dirty;
}

bool TabSessionStore::hasRunningTask() const
{
    for (const OpenSession& session : sessions_) {
        if (taskRunning(session)) {
            return true;
        }
    }
    return false;
}

void TabSessionStore::cancelAllTasks() const
{
    for (const OpenSession& session : sessions_) {
        if (session.contract && session.contract->isBusy()) {
            session.contract->requestCancel();
        }
    }
}

void TabSessionStore::captureState(int index)
{
    if (index < 0 || index >= sessions_.size()) {
        return;
    }
    OpenSession& session = sessions_[index];
    QWidget* focus = QApplication::focusWidget();
    if (focus && session.page && (focus == session.page || session.page->isAncestorOf(focus))
        && !focus->objectName().isEmpty()) {
        session.focusObjectName = focus->objectName();
    }
    session.state = workflowState(session.workflowId, session.page);
    session.dirty = session.state != session.baselineState;
    emit sessionTabChanged(index);
}

bool TabSessionStore::markDirty(const QString& sessionId, bool restoring, int* outIndex)
{
    if (restoring || sessionId.isEmpty()) {
        return false;
    }
    const int index = sessionIndex(sessionId);
    if (index < 0) {
        return false;
    }
    OpenSession& session = sessions_[index];
    session.state = workflowState(session.workflowId, session.page);
    session.dirty = session.state != session.baselineState;
    if (outIndex) *outIndex = index;
    emit sessionTabChanged(index);
    return true;
}

void TabSessionStore::dirtySummary(int* dirtyCount, bool* hasUnsavedEdits, bool* hasBinaryEdits) const
{
    int dirty = 0;
    bool unsaved = false;
    bool binaryEdits = false;
    for (const OpenSession& session : sessions_) {
        const bool contentDirty = pageHasUnsavedEdits(session);
        if (contentDirty) {
            unsaved = true;
            if (session.workflowId == QLatin1String(workflowid::kBinary)) {
                binaryEdits = true;
            }
        }
        if (hasBlockingParamDirty(session) || contentDirty) {
            ++dirty;
        }
    }
    if (dirtyCount) *dirtyCount = dirty;
    if (hasUnsavedEdits) *hasUnsavedEdits = unsaved;
    if (hasBinaryEdits) *hasBinaryEdits = binaryEdits;
}

QStringList TabSessionStore::rememberedSessionPaths() const
{
    return settingsstore::readSavedSessionPaths(kHomeSessionLimit);
}

void TabSessionStore::rememberSession(const QString& path)
{
    const QString normalized = QDir::toNativeSeparators(path.trimmed());
    if (normalized.isEmpty()) {
        return;
    }
    QStringList paths = rememberedSessionPaths();
    paths.removeAll(normalized);
    paths.prepend(normalized);
    while (paths.size() > kHomeSessionLimit) {
        paths.removeLast();
    }
    settingsstore::writeSavedSessionPaths(paths);
    emit homeListsChanged();
}

void TabSessionStore::forgetSession(const QString& path)
{
    const QString normalized = QDir::toNativeSeparators(path.trimmed());
    QStringList paths = rememberedSessionPaths();
    paths.removeAll(normalized);
    settingsstore::writeSavedSessionPaths(paths);
    emit homeListsChanged();
}

bool TabSessionStore::currentBinaryState(QStackedWidget* stack, QJsonObject* state) const
{
    if (!state) {
        return false;
    }
    const auto extract = [&](QWidget* page) {
        const QJsonObject st = workflowState(workflowid::id(workflowid::kBinary), page);
        if (st.value(QStringLiteral("binaryLeftPath")).toString().trimmed().isEmpty()
            || st.value(QStringLiteral("binaryRightPath")).toString().trimmed().isEmpty()) {
            return false;
        }
        *state = st;
        return true;
    };
    const int activeIdx = activeSessionIndex();
    if (activeIdx >= 0 && sessions_.at(activeIdx).workflowId == QLatin1String(workflowid::kBinary)
        && stack && stack->currentWidget() == sessions_.at(activeIdx).page) {
        return extract(sessions_.at(activeIdx).page);
    }
    for (int i = sessions_.size() - 1; i >= 0; --i) {
        if (sessions_.at(i).workflowId == QLatin1String(workflowid::kBinary) && sessions_.at(i).page) {
            if (extract(sessions_.at(i).page)) {
                return true;
            }
        }
    }
    return false;
}

bool TabSessionStore::currentAutoSession(QStackedWidget* stack,
                                         QString* workflowId,
                                         QString* title,
                                         QJsonObject* state) const
{
    if (!workflowId || !title || !state) {
        return false;
    }
    const auto extract = [&](const OpenSession& s) {
        if (!s.page) {
            return false;
        }
        const QJsonObject st = workflowState(s.workflowId, s.page);
        const QStringList paths = workflowfactory::visibleSessionPaths(s.workflowId, st);
        if (paths.value(0).trimmed().isEmpty() || paths.value(1).trimmed().isEmpty()) {
            return false;
        }
        *workflowId = s.workflowId;
        *title = i18n::tr("上次") + workflowTitle(s.workflowId);
        *state = st;
        return true;
    };
    const int activeIdx = activeSessionIndex();
    if (activeIdx >= 0 && stack && stack->currentWidget() == sessions_.at(activeIdx).page
        && extract(sessions_.at(activeIdx))) {
        return true;
    }
    for (int i = sessions_.size() - 1; i >= 0; --i) {
        if (extract(sessions_.at(i))) {
            return true;
        }
    }
    return false;
}

bool TabSessionStore::autoSavedSessionState(QJsonObject* state) const
{
    return settingsstore::readAutoBinarySessionState(state);
}

void TabSessionStore::saveAutoSession(QStackedWidget* stack)
{
    settingsstore::AutoSessionRecord record;
    if (!currentAutoSession(stack, &record.workflowId, &record.title, &record.state)) {
        return;
    }
    const QByteArray digest = record.workflowId.toUtf8() + '\x1F'
        + record.title.toUtf8() + '\x1F'
        + QJsonDocument(record.state).toJson(QJsonDocument::Compact);
    if (digest == lastAutoSessionDigest_) {
        return;
    }
    lastAutoSessionDigest_ = digest;
    settingsstore::writeAutoSessionRecord(record);
    emit homeListsChanged();
}

void TabSessionStore::prefetchSavedSessionMetaAsync()
{
    if (!metaPrefetchHost_ || metaPrefetchHost_->isRunning()) {
        return;
    }
    const QStringList paths = rememberedSessionPaths();
    if (paths.isEmpty()) {
        return;
    }
    struct PrefetchResult {
        QHash<QString, CachedSessionMeta> entries;
    };
    auto box = std::make_shared<PrefetchResult>();
    const QPointer<TabSessionStore> self(this);
    metaPrefetchHost_->start(
        [paths, box](const std::atomic_bool& canceled,
                     const comparetask::AsyncTaskHost::ProgressReporter&) {
            for (const QString& path : paths) {
                if (canceled.load(std::memory_order_acquire)) {
                    break;
                }
                const QFileInfo info(path);
                const bool exists = info.exists() && info.isFile();
                CachedSessionMeta meta;
                meta.mtimeMs = exists ? info.lastModified().toMSecsSinceEpoch() : -1;
                meta.fileSize = exists ? info.size() : -1;
                bincompare::WorkflowSession ws;
                QString err;
                if (exists && bincompare::loadWorkflowSession(path, &ws, &err)) {
                    const QStringList visible = workflowfactory::visibleSessionPaths(ws.workflowId, ws.state);
                    meta.valid = true;
                    meta.title = ws.title;
                    meta.subtitle = compactPathName(visible.value(0)) + i18n::tr("  ↔  ")
                        + compactPathName(visible.value(1));
                    meta.leftPath = QDir::toNativeSeparators(visible.value(0));
                    meta.rightPath = QDir::toNativeSeparators(visible.value(1));
                    meta.type = TabSessionStore::workflowTitle(ws.workflowId);
                    meta.workflowId = ws.workflowId;
                    meta.locked = ws.locked;
                    meta.inheritFolderRules = ws.inheritFolderRules;
                } else {
                    const QString fallbackTitle = info.completeBaseName().isEmpty()
                        ? info.fileName() : info.completeBaseName();
                    meta.valid = false;
                    meta.title = fallbackTitle.isEmpty() ? path : fallbackTitle;
                    meta.subtitle = i18n::tr("会话文件不可用或格式不受支持");
                    meta.type = i18n::tr("会话");
                    meta.locked = false;
                }
                box->entries.insert(path, meta);
            }
            comparetask::AsyncTaskOutcome out;
            out.ok = true;
            out.canceled = canceled.load(std::memory_order_acquire);
            return out;
        },
        [self, box](const comparetask::AsyncTaskOutcome& out) {
            if (!self || out.canceled || box->entries.isEmpty()) {
                return;
            }
            bool changed = false;
            for (auto it = box->entries.constBegin(); it != box->entries.constEnd(); ++it) {
                const auto cur = self->sessionMetaCache_.constFind(it.key());
                if (cur == self->sessionMetaCache_.constEnd()
                    || cur->mtimeMs != it->mtimeMs
                    || cur->fileSize != it->fileSize
                    || cur->title != it->title) {
                    self->sessionMetaCache_.insert(it.key(), it.value());
                    changed = true;
                }
            }
            if (changed) {
                emit self->homeListsChanged();
            }
        });
}

QVariantMap TabSessionStore::workflowSessionEntry(
    const bincompare::WorkflowSession& session,
    const QString& path,
    bool available,
    int sourceIndex) const
{
    const QStringList paths = workflowfactory::visibleSessionPaths(session.workflowId, session.state);
    QVariantMap entry;
    entry.insert(QStringLiteral("title"), session.title);
    entry.insert(QStringLiteral("subtitle"),
                 compactPathName(paths.value(0)) + i18n::tr("  ↔  ")
                     + compactPathName(paths.value(1)));
    entry.insert(QStringLiteral("leftPath"), QDir::toNativeSeparators(paths.value(0)));
    entry.insert(QStringLiteral("rightPath"), QDir::toNativeSeparators(paths.value(1)));
    entry.insert(QStringLiteral("path"), path);
    entry.insert(QStringLiteral("type"), workflowTitle(session.workflowId));
    entry.insert(QStringLiteral("workflowId"), session.workflowId);
    entry.insert(QStringLiteral("available"), available);
    entry.insert(QStringLiteral("locked"), session.locked);
    entry.insert(QStringLiteral("inheritFolderRules"), session.inheritFolderRules);
    entry.insert(QStringLiteral("sourceIndex"), sourceIndex);
    return entry;
}

QVariantList TabSessionStore::savedSessionEntries(bool allowDiskRead) const
{
    QVariantList entries;
    const QStringList paths = rememberedSessionPaths();
    for (int index = 0; index < paths.size(); ++index) {
        const QString path = paths.at(index);
        const QString rawFolder = settingsstore::readSavedSessionFolder(path);
        const QString folder = rawFolder;
        const bool pinned = settingsstore::readSavedSessionPinned(path);

        auto cacheIt = sessionMetaCache_.find(path);
        if (!allowDiskRead) {
            QVariantMap entry;
            if (cacheIt != sessionMetaCache_.end()) {
                const CachedSessionMeta& meta = cacheIt.value();
                entry.insert(QStringLiteral("title"), meta.title);
                entry.insert(QStringLiteral("subtitle"), meta.subtitle);
                if (meta.valid) {
                    entry.insert(QStringLiteral("leftPath"), meta.leftPath);
                    entry.insert(QStringLiteral("rightPath"), meta.rightPath);
                }
                entry.insert(QStringLiteral("type"), meta.type);
                entry.insert(QStringLiteral("workflowId"), meta.workflowId);
                entry.insert(QStringLiteral("available"), meta.valid);
                entry.insert(QStringLiteral("locked"), meta.locked);
                entry.insert(QStringLiteral("inheritFolderRules"), meta.inheritFolderRules);
            } else {
                const QFileInfo nameOnly(path);
                const QString fallbackTitle = nameOnly.completeBaseName().isEmpty()
                    ? nameOnly.fileName() : nameOnly.completeBaseName();
                entry.insert(QStringLiteral("title"), fallbackTitle.isEmpty() ? path : fallbackTitle);
                entry.insert(QStringLiteral("subtitle"), i18n::tr("正在后台读取会话信息…"));
                entry.insert(QStringLiteral("type"), i18n::tr("会话"));
                entry.insert(QStringLiteral("available"), true);
                entry.insert(QStringLiteral("locked"), false);
                entry.insert(QStringLiteral("inheritFolderRules"), true);
                entry.insert(QStringLiteral("pendingMeta"), true);
            }
            entry.insert(QStringLiteral("path"), path);
            entry.insert(QStringLiteral("sourceIndex"), index);
            entry.insert(QStringLiteral("folder"), folder);
            entry.insert(QStringLiteral("pinned"), pinned);
            const QString wfId = entry.value(QStringLiteral("workflowId")).toString();
            const int inhCount = (!folder.isEmpty() && !wfId.isEmpty()
                                  && entry.value(QStringLiteral("inheritFolderRules"), true).toBool())
                ? sessionfoldertree::effectiveWorkflowRules(folder, wfId).size()
                : 0;
            entry.insert(QStringLiteral("inheritedRuleCount"), inhCount);
            entries.append(entry);
            continue;
        }

        const QFileInfo info(path);
        const bool exists = info.exists() && info.isFile();
        const qint64 mtimeMs = exists ? info.lastModified().toMSecsSinceEpoch() : -1;
        const qint64 fileSize = exists ? info.size() : -1;

        if (cacheIt == sessionMetaCache_.end()
            || cacheIt->mtimeMs != mtimeMs
            || cacheIt->fileSize != fileSize) {
            CachedSessionMeta meta;
            meta.mtimeMs = mtimeMs;
            meta.fileSize = fileSize;
            bincompare::WorkflowSession workflowSession;
            QString workflowError;
            if (exists && bincompare::loadWorkflowSession(path, &workflowSession, &workflowError)) {
                const QVariantMap parsed = workflowSessionEntry(workflowSession, path, true, index);
                meta.valid = true;
                meta.title = parsed.value(QStringLiteral("title")).toString();
                meta.subtitle = parsed.value(QStringLiteral("subtitle")).toString();
                meta.leftPath = parsed.value(QStringLiteral("leftPath")).toString();
                meta.rightPath = parsed.value(QStringLiteral("rightPath")).toString();
                meta.type = parsed.value(QStringLiteral("type")).toString();
                meta.workflowId = workflowSession.workflowId;
                meta.locked = workflowSession.locked;
                meta.inheritFolderRules = workflowSession.inheritFolderRules;
            } else {
                const QString fallbackTitle = info.completeBaseName().isEmpty()
                    ? info.fileName() : info.completeBaseName();
                meta.valid = false;
                meta.title = fallbackTitle.isEmpty() ? path : fallbackTitle;
                meta.subtitle = i18n::tr("会话文件不可用或格式不受支持");
                meta.type = i18n::tr("会话");
                meta.locked = false;
            }
            cacheIt = sessionMetaCache_.insert(path, meta);
        }

        const CachedSessionMeta& meta = cacheIt.value();
        QVariantMap entry;
        entry.insert(QStringLiteral("title"), meta.title);
        entry.insert(QStringLiteral("subtitle"), meta.subtitle);
        if (meta.valid) {
            entry.insert(QStringLiteral("leftPath"), meta.leftPath);
            entry.insert(QStringLiteral("rightPath"), meta.rightPath);
        }
        entry.insert(QStringLiteral("path"), path);
        entry.insert(QStringLiteral("type"), meta.type);
        entry.insert(QStringLiteral("workflowId"), meta.workflowId);
        entry.insert(QStringLiteral("available"), meta.valid);
        entry.insert(QStringLiteral("locked"), meta.locked);
        entry.insert(QStringLiteral("inheritFolderRules"), meta.inheritFolderRules);
        entry.insert(QStringLiteral("sourceIndex"), index);
        entry.insert(QStringLiteral("folder"), folder);
        entry.insert(QStringLiteral("pinned"), pinned);
        const int inhCount = (!folder.isEmpty() && !meta.workflowId.isEmpty() && meta.inheritFolderRules)
            ? sessionfoldertree::effectiveWorkflowRules(folder, meta.workflowId).size()
            : 0;
        entry.insert(QStringLiteral("inheritedRuleCount"), inhCount);
        entries.append(entry);
    }
    return entries;
}

QVariantList TabSessionStore::savedEntries() const
{
    QVariantList entries;
    settingsstore::AutoSessionRecord record;
    if (settingsstore::readAutoSessionRecord(&record)) {
        bincompare::WorkflowSession autoSession;
        autoSession.workflowId = record.workflowId;
        autoSession.title = record.title.isEmpty()
            ? i18n::tr("上次") + workflowTitle(record.workflowId)
            : record.title;
        autoSession.state = record.state;
        entries.append(workflowSessionEntry(autoSession, QString(), true, 0));
    }
    return entries;
}

bool TabSessionStore::renameSavedSession(int index, const QString& title, QString* error)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) {
        if (error) *error = i18n::tr("保存会话索引无效。");
        return false;
    }
    const QString trimmedTitle = title.trimmed();
    if (trimmedTitle.isEmpty() || trimmedTitle.size() > 128) {
        if (error) *error = i18n::tr("会话名称不能为空且不能超过 128 个字符。");
        return false;
    }
    bincompare::WorkflowSession session;
    QString loadError;
    if (!bincompare::loadWorkflowSession(paths.at(index), &session, &loadError)) {
        if (error) *error = i18n::tr("会话文件不可用或已损坏，无法重命名。");
        return false;
    }
    if (session.locked) {
        if (error) *error = i18n::tr("会话已锁定，不能重命名；请先解锁。");
        return false;
    }
    session.title = trimmedTitle;
    if (!bincompare::saveWorkflowSession(paths.at(index), session, error)) {
        return false;
    }
    for (int openIndex = 0; openIndex < sessions_.size(); ++openIndex) {
        if (sessions_.at(openIndex).savedPath == paths.at(index)) {
            sessions_[openIndex].title = trimmedTitle;
            emit sessionTabChanged(openIndex);
        }
    }
    emit homeListsChanged();
    return true;
}

bool TabSessionStore::removeSavedSession(int index, QString* error)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) {
        if (error) *error = i18n::tr("保存会话索引无效。");
        return false;
    }
    bincompare::WorkflowSession session;
    QString loadError;
    if (bincompare::loadWorkflowSession(paths.at(index), &session, &loadError)
        && session.locked) {
        if (error) *error = i18n::tr("会话已锁定，不能删除保存记录；请先解锁。");
        return false;
    }
    forgetSession(paths.at(index));
    return true;
}

bool TabSessionStore::lockSaved(int index, bool locked, QString* error)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) {
        if (error) *error = i18n::tr("保存会话索引无效。");
        return false;
    }
    bincompare::WorkflowSession session;
    QString loadError;
    if (!bincompare::loadWorkflowSession(paths.at(index), &session, &loadError)) {
        if (error) *error = i18n::tr("会话文件不可用或已损坏，无法锁定。");
        return false;
    }
    session.locked = locked;
    if (!bincompare::saveWorkflowSession(paths.at(index), session, error)) {
        return false;
    }
    for (int openIndex = 0; openIndex < sessions_.size(); ++openIndex) {
        if (sessions_.at(openIndex).savedPath == paths.at(index)) {
            sessions_[openIndex].locked = locked;
            emit sessionTabChanged(openIndex);
        }
    }
    emit homeListsChanged();
    return true;
}

void TabSessionStore::setHomeSessionFolder(int index, const QString& folder)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) return;
    const QString norm = settingsstore::normalizeSessionFolderPath(folder);
    if (!norm.isEmpty()) {
        sessionfoldertree::createFolder(norm);
    }
    settingsstore::writeSavedSessionFolder(paths.at(index), norm);
    emit homeListsChanged();
}

bool TabSessionStore::setSavedSessionInheritRules(int index, bool inherit, QString* error)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) {
        if (error) *error = i18n::tr("保存会话索引无效。");
        return false;
    }
    bincompare::WorkflowSession session;
    QString loadError;
    if (!bincompare::loadWorkflowSession(paths.at(index), &session, &loadError)) {
        if (error) *error = i18n::tr("会话文件不可用或已损坏，无法修改继承设置。");
        return false;
    }
    if (session.locked) {
        if (error) *error = i18n::tr("会话已锁定，无法修改继承设置；请先解锁。");
        return false;
    }
    session.inheritFolderRules = inherit;
    if (inherit) {
        session.overriddenRuleKeys.clear();
    }
    if (!bincompare::saveWorkflowSession(paths.at(index), session, error)) {
        return false;
    }
    sessionMetaCache_.remove(paths.at(index));
    emit homeListsChanged();
    return true;
}

QStringList TabSessionStore::allSessionFolders() const
{
    return sessionfoldertree::allFolders(rememberedSessionPaths());
}

bool TabSessionStore::createSessionFolder(const QString& folderPath, QString* error)
{
    if (!sessionfoldertree::createFolder(folderPath, error)) {
        return false;
    }
    emit homeListsChanged();
    return true;
}

bool TabSessionStore::renameOrMoveSessionFolder(const QString& oldPath,
                                                const QString& newPath,
                                                QString* error)
{
    if (!sessionfoldertree::renameOrMoveFolder(oldPath, newPath, rememberedSessionPaths(), error)) {
        return false;
    }
    emit homeListsChanged();
    return true;
}

bool TabSessionStore::deleteSessionFolder(const QString& folderPath,
                                          bool moveSessionsToParent,
                                          QString* error)
{
    if (!sessionfoldertree::deleteFolder(folderPath, rememberedSessionPaths(), moveSessionsToParent, error)) {
        return false;
    }
    emit homeListsChanged();
    return true;
}

void TabSessionStore::notifySessionFolderRulesChanged()
{
    emit homeListsChanged();
}

void TabSessionStore::togglePinHomeSession(int index)
{
    const QStringList paths = rememberedSessionPaths();
    if (index < 0 || index >= paths.size()) return;
    const QString path = paths.at(index);
    settingsstore::writeSavedSessionPinned(path, !settingsstore::readSavedSessionPinned(path));
    emit homeListsChanged();
}

bincompare::CompareWorkspace TabSessionStore::buildWorkspace(const QRect& windowGeometry, bool maximized)
{
    captureState(activeSessionIndex());
    bincompare::CompareWorkspace workspace;
    workspace.windowX = windowGeometry.x();
    workspace.windowY = windowGeometry.y();
    workspace.windowWidth = windowGeometry.width();
    workspace.windowHeight = windowGeometry.height();
    workspace.maximized = maximized;
    workspace.activeSessionId = activeSessionId_.isEmpty()
        ? QStringLiteral("workbench") : activeSessionId_;
    for (int index = 0; index < sessions_.size(); ++index) {
        OpenSession& session = sessions_[index];
        session.state = workflowState(session.workflowId, session.page);
        bincompare::WorkspaceEntry entry;
        entry.sessionId = session.sessionId;
        entry.workflowId = session.workflowId;
        entry.title = session.title;
        entry.state = session.state;
        entry.locked = session.locked;
        workspace.entries.append(entry);
    }
    return workspace;
}

bool TabSessionStore::validateWorkspace(const bincompare::CompareWorkspace& workspace,
                                        QString* error) const
{
    if (!bincompare::validateCompareWorkspace(workspace, error)) {
        return false;
    }
    for (const bincompare::WorkspaceEntry& entry : workspace.entries) {
        if (!workflowfactory::validateWorkflowState(entry.workflowId, entry.state, error)) {
            return false;
        }
    }
    return true;
}

bool TabSessionStore::validateWorkspaceEntry(const bincompare::WorkspaceEntry& entry,
                                             QString* error) const
{
    bincompare::CompareWorkspace workspace;
    workspace.activeSessionId = entry.sessionId;
    workspace.entries.append(entry);
    return validateWorkspace(workspace, error);
}

bool TabSessionStore::saveCurrentSessionFile(const QString& path,
                                             bool saveAsCopy,
                                             QString* error)
{
    const int index = activeSessionIndex();
    if (index < 0) {
        if (error) *error = i18n::tr("当前没有可保存的会话。");
        return false;
    }
    if (hasRunningTask()) {
        if (error) *error = i18n::tr("当前任务正在运行，不能保存稳定会话。");
        return false;
    }
    if (path.trimmed().isEmpty()) {
        if (error) *error = i18n::tr("会话保存路径不能为空。");
        return false;
    }
    captureState(index);
    OpenSession& openSession = sessions_[index];
    if (openSession.locked && !saveAsCopy) {
        if (error) *error = i18n::tr("会话已锁定，不能覆盖保存；请先解锁或使用会话另存为。");
        return false;
    }
    bincompare::WorkspaceEntry entry;
    entry.sessionId = openSession.sessionId;
    entry.workflowId = openSession.workflowId;
    entry.title = openSession.title;
    entry.state = openSession.state;
    entry.locked = saveAsCopy ? false : openSession.locked;
    if (!validateWorkspaceEntry(entry, error)) {
        return false;
    }
    bincompare::WorkflowSession session;
    session.sessionId = entry.sessionId;
    session.workflowId = entry.workflowId;
    session.title = entry.title;
    session.state = entry.state;
    session.locked = entry.locked;
    if (!saveAsCopy) {
        bincompare::WorkflowSession existing;
        QString ignoreErr;
        if (bincompare::loadWorkflowSession(path, &existing, &ignoreErr)) {
            session.inheritFolderRules = existing.inheritFolderRules;
        }
        const QString folder = settingsstore::readSavedSessionFolder(path);
        if (session.inheritFolderRules && !folder.isEmpty()) {
            session.overriddenRuleKeys = sessionfoldertree::computeOverriddenRuleKeys(
                session.workflowId, session.state, folder);
        }
    }
    if (!bincompare::saveWorkflowSession(path, session, error)) {
        return false;
    }
    openSession.savedPath = QDir::toNativeSeparators(path);
    openSession.locked = session.locked;
    openSession.baselineState = openSession.state;
    openSession.dirty = false;
    openSession.trackParamDirty = true;
    rememberSession(path);
    emit sessionTabChanged(index);
    return true;
}

bool TabSessionStore::loadSessionEntry(const QString& path,
                                       bincompare::WorkspaceEntry* outEntry,
                                       QString* error) const
{
    if (!outEntry) return false;
    if (hasRunningTask()) {
        if (error) *error = i18n::tr("当前任务正在运行，不能载入会话。");
        return false;
    }
    if (sessions_.size() >= kMaximumOpenSessions) {
        if (error) *error = i18n::tr("当前工作区最多只能打开 64 个会话。");
        return false;
    }
    bincompare::WorkflowSession saved;
    if (!bincompare::loadWorkflowSession(path, &saved, error)) {
        return false;
    }
    const QString folder = settingsstore::readSavedSessionFolder(path);
    const QJsonObject effectiveState = sessionfoldertree::applyInheritedRules(
        saved.workflowId, saved.state, folder, saved.inheritFolderRules, saved.overriddenRuleKeys);
    bincompare::WorkspaceEntry entry;
    entry.sessionId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    entry.workflowId = saved.workflowId;
    entry.title = saved.title;
    entry.state = effectiveState;
    entry.locked = saved.locked;
    if (!validateWorkspaceEntry(entry, error)) {
        return false;
    }
    *outEntry = entry;
    return true;
}

bool TabSessionStore::exportCurrentSessionScript(const QString& path, QString* error)
{
    const int index = activeSessionIndex();
    if (index < 0 || index >= sessions_.size()) {
        if (error) *error = i18n::tr("当前没有可导出的活动比较会话。");
        return false;
    }
    captureState(index);
    const OpenSession& openSession = sessions_.at(index);
    const QString scriptText =
        scriptengine::generateSessionScript(openSession.workflowId, openSession.state);
    return atomicwriter::writeBytes(path, scriptText.toUtf8(), error);
}

bool TabSessionStore::saveWorkspaceFile(const QString& path,
                                        const QRect& windowGeometry,
                                        bool maximized,
                                        QString* error)
{
    if (hasRunningTask()) {
        if (error) *error = i18n::tr("当前任务正在运行，不能保存稳定工作区。");
        return false;
    }
    const bincompare::CompareWorkspace workspace = buildWorkspace(windowGeometry, maximized);
    if (!validateWorkspace(workspace, error)) {
        return false;
    }
    if (!bincompare::saveCompareWorkspace(path, workspace, error)) {
        return false;
    }
    for (int index = 0; index < sessions_.size(); ++index) {
        sessions_[index].baselineState = sessions_.at(index).state;
        sessions_[index].dirty = false;
        sessions_[index].trackParamDirty = !sessions_.at(index).savedPath.isEmpty()
            || !isReadOnlyWorkflow(sessions_.at(index).workflowId);
        emit sessionTabChanged(index);
    }
    return true;
}

bool TabSessionStore::loadWorkspaceData(const QString& path,
                                        bincompare::CompareWorkspace* outWorkspace,
                                        QString* error) const
{
    if (!outWorkspace) return false;
    if (hasRunningTask()) {
        if (error) *error = i18n::tr("当前任务正在运行，不能载入工作区。");
        return false;
    }
    bincompare::CompareWorkspace workspace;
    if (!bincompare::loadCompareWorkspace(path, &workspace, error)
        || !validateWorkspace(workspace, error)) {
        return false;
    }
    *outWorkspace = workspace;
    return true;
}
