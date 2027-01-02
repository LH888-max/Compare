#include "homepagewidget.h"
#include "i18n.h"

#include "apptheme.h"
#include "appversion.h"
#include "comparewindow.h"
#include "homedropzone.h"
#include "homesessiondetailcard.h"
#include "sessionfoldertree.h"
#include "smoothscroll.h"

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

struct FolderTreeNode {
    QString name;
    QString path;
    std::map<QString, std::unique_ptr<FolderTreeNode>> children;
    QVariantList sessions;
};

int countSubtree(const FolderTreeNode& node)
{
    int count = node.sessions.size();
    for (const auto& pair : node.children) {
        count += countSubtree(*pair.second);
    }
    return count;
}

void emitTreeRows(const FolderTreeNode& node,
                  int depth,
                  bool singleDefault,
                  bool searching,
                  const QHash<QString, bool>& collapsedFolders,
                  int& flatIndex,
                  QList<HomeSessionTreeRow>& out)
{
    for (const auto& pair : node.children) {
        const FolderTreeNode& child = *pair.second;
        const bool collapsed = !searching && collapsedFolders.value(child.path, false);
        const int cnt = countSubtree(child);
        if (!singleDefault) {
            HomeSessionTreeRow row;
            row.kind = QStringLiteral("folder");
            row.name = child.name;
            row.path = child.path;
            row.depth = depth;
            row.count = cnt;
            if (child.path != QLatin1String(i18n::kDefaultSessionFolderToken)) {
                row.ownRuleCount = sessionfoldertree::readOwnFolderRules(child.path).ruleCount();
                row.effectiveRuleCount = sessionfoldertree::effectiveFolderConfig(child.path).ruleCount();
            }
            row.expanded = !collapsed;
            out.append(row);
        }
        if (!collapsed) {
            const int childDepth = singleDefault ? depth : (depth + 1);
            emitTreeRows(child, childDepth, singleDefault, searching,
                         collapsedFolders, flatIndex, out);
            for (const QVariant& sv : child.sessions) {
                HomeSessionTreeRow sRow;
                sRow.kind = QStringLiteral("session");
                sRow.entry = sv.toMap();
                sRow.depth = childDepth;
                sRow.flatIndex = flatIndex++;
                out.append(sRow);
            }
        }
    }
}

} // namespace

QString HomePageWidget::workflowIds() const
{
    return QStringLiteral("binary,folder,foldersync,text,merge,foldermerge,image,archive,table,executable,media,registry");
}
QString HomePageWidget::versionText() const
{
    return QStringLiteral(BINARY_FILE_COMPARER_VERSION) + i18n::tr(" · 会话主页");
}
int HomePageWidget::savedSessionCount() const
{
    if (sessionsDirty_) const_cast<HomePageWidget*>(this)->refreshSessions();
    return filteredSavedSessions_.size();
}
int HomePageWidget::autoSavedSessionCount() const
{
    if (sessionsDirty_) const_cast<HomePageWidget*>(this)->refreshSessions();
    return filteredAutoSessions_.size();
}
bool HomePageWidget::isDarkMode() const { return apptheme::isDark(); }
QColor HomePageWidget::bgCanvas() const { return apptheme::tokens(apptheme::isDark()).canvas; }
QColor HomePageWidget::bgCard() const { return apptheme::tokens(apptheme::isDark()).surface; }
QColor HomePageWidget::bgRail() const { return apptheme::tokens(apptheme::isDark()).sidebar; }
QColor HomePageWidget::borderHairline() const { return apptheme::tokens(apptheme::isDark()).border; }
QColor HomePageWidget::textPrimary() const { return apptheme::tokens(apptheme::isDark()).textPrimary; }
QString HomePageWidget::sessionSearchText() const { return sessionSearchText_; }
QString HomePageWidget::selectedSessionGroup() const { return selectedSessionGroup_; }
int HomePageWidget::selectedSessionIndex() const { return selectedSessionIndex_; }

void HomePageWidget::setSessionSearchText(const QString& text)
{
    if (sessionSearchText_ == text) return;
    sessionSearchText_ = text;
    if (sessionRail_) sessionRail_->setSearchText(text);
    selectedSessionGroup_.clear();
    selectedSessionIndex_ = 0;
    refreshSessions();
}

void HomePageWidget::selectHomeSession(const QString& group, int index)
{
    selectedSessionGroup_ = group;
    selectedSessionIndex_ = index;
    if (group == QLatin1String("saved")
        && selectedSessionEntry().value(QStringLiteral("pendingMeta")).toBool()) {
        refreshSessions(true);
    } else {
        syncUiState();
    }
    emit selectionChanged();
}

bool HomePageWidget::sessionMatches(const QVariantMap& entry) const
{
    const QString needle = sessionSearchText_.trimmed().toLower();
    if (needle.isEmpty()) return true;
    const QString hay = (entry.value(QStringLiteral("title")).toString() + QLatin1Char(' ')
                         + entry.value(QStringLiteral("type")).toString() + QLatin1Char(' ')
                         + entry.value(QStringLiteral("folder")).toString() + QLatin1Char(' ')
                         + entry.value(QStringLiteral("leftPath")).toString() + QLatin1Char(' ')
                         + entry.value(QStringLiteral("rightPath")).toString())
                            .toLower();
    return hay.contains(needle);
}

QVariantMap HomePageWidget::selectedSessionEntry() const
{
    if (selectedSessionGroup_ == QLatin1String("auto")
        && selectedSessionIndex_ >= 0
        && selectedSessionIndex_ < filteredAutoSessions_.size()) {
        return filteredAutoSessions_.at(selectedSessionIndex_).toMap();
    }
    if (selectedSessionGroup_ == QLatin1String("saved")
        && selectedSessionIndex_ >= 0
        && selectedSessionIndex_ < filteredSavedSessions_.size()) {
        return filteredSavedSessions_.at(selectedSessionIndex_).toMap();
    }
    return {};
}

bool HomePageWidget::hasSelectedSession() const
{
    return !selectedSessionEntry().isEmpty();
}

void HomePageWidget::openSelectedHomeSession()
{
    const QVariantMap entry = selectedSessionEntry();
    if (entry.isEmpty() || !entry.value(QStringLiteral("available")).toBool()) return;
    if (workspace_) {
        workspace_->openHomeSession(selectedSessionGroup_,
                                    entry.value(QStringLiteral("sourceIndex")).toInt());
    }
}

void HomePageWidget::activateWorkflow(const QString& workflowId)
{
    emit workflowActivated(workflowId);
    if (workspace_) workspace_->launchWorkflow(workflowId);
}

void HomePageWidget::refreshSessions(bool allowDiskRead)
{
    sessionsDirty_ = false;
    const QVariantList allSaved = workspace_ ? workspace_->savedSessionEntries(allowDiskRead) : QVariantList{};
    const QVariantList allAuto = workspace_ ? workspace_->savedEntries() : QVariantList{};
    totalSavedCount_ = allSaved.size();
    totalAutoCount_ = allAuto.size();

    const QString defaultToken = QString::fromLatin1(i18n::kDefaultSessionFolderToken);
    const QString defaultLabel = i18n::tr("默认");
    const QStringList allKnownFolders = workspace_ ? workspace_->allSessionFolders() : QStringList{};
    savedFolders_.clear();
    QSet<QString> seenFolders;
    for (const QString& f : allKnownFolders) {
        if (!f.isEmpty() && !seenFolders.contains(f)) {
            seenFolders.insert(f);
            savedFolders_.append(f);
        }
    }
    for (const QVariant& item : allSaved) {
        const QString f = item.toMap().value(QStringLiteral("folder")).toString();
        const QString norm = f.isEmpty() ? defaultToken : f;
        if (!seenFolders.contains(norm)) {
            seenFolders.insert(norm);
            savedFolders_.append(norm);
        }
    }
    if (!selectedFolderFilter_.isEmpty() && !seenFolders.contains(selectedFolderFilter_)) {
        selectedFolderFilter_.clear();
    }

    filteredAutoSessions_.clear();
    for (const QVariant& item : allAuto) {
        if (sessionMatches(item.toMap())) filteredAutoSessions_.append(item);
    }

    filteredSavedSessions_.clear();
    for (const QVariant& item : allSaved) {
        const QVariantMap m = item.toMap();
        if (!sessionMatches(m)) continue;
        const QString folder = m.value(QStringLiteral("folder")).toString();
        const QString effFolder = folder.isEmpty() ? defaultToken : folder;
        if (!selectedFolderFilter_.isEmpty()
            && effFolder != selectedFolderFilter_
            && !effFolder.startsWith(selectedFolderFilter_ + QLatin1Char('/'))) {
            continue;
        }
        filteredSavedSessions_.append(item);
    }

    savedTreeRows_.clear();
    int flatIdx = 0;
    QVariantList pinned;
    for (const QVariant& item : filteredSavedSessions_) {
        if (item.toMap().value(QStringLiteral("pinned")).toBool()) pinned.append(item);
    }
    if (!pinned.isEmpty()) {
        HomeSessionTreeRow sec;
        sec.kind = QStringLiteral("section");
        sec.label = i18n::tr("已置顶");
        sec.count = pinned.size();
        sec.path = QStringLiteral("__pinned__");
        savedTreeRows_.append(sec);
        for (const QVariant& pv : pinned) {
            HomeSessionTreeRow row;
            row.kind = QStringLiteral("session");
            row.entry = pv.toMap();
            row.flatIndex = flatIdx++;
            row.pinnedRow = true;
            savedTreeRows_.append(row);
        }
    }

    FolderTreeNode rootNode;
    const bool searching = !sessionSearchText_.trimmed().isEmpty();
    if (!searching) {
        for (const QString& folderPath : allKnownFolders) {
            if (!selectedFolderFilter_.isEmpty()
                && folderPath != selectedFolderFilter_
                && !folderPath.startsWith(selectedFolderFilter_ + QLatin1Char('/'))) {
                continue;
            }
            const QStringList parts = folderPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            FolderTreeNode* cur = &rootNode;
            QString acc;
            for (const QString& seg : parts) {
                acc = acc.isEmpty() ? seg : (acc + QLatin1Char('/') + seg);
                auto& child = cur->children[seg];
                if (!child) {
                    child = std::make_unique<FolderTreeNode>();
                    child->name = seg;
                    child->path = acc;
                }
                cur = child.get();
            }
        }
    }
    for (const QVariant& item : filteredSavedSessions_) {
        const QVariantMap m = item.toMap();
        const QString folderPath = m.value(QStringLiteral("folder")).toString();
        if (folderPath.isEmpty()) {
            auto& child = rootNode.children[defaultToken];
            if (!child) {
                child = std::make_unique<FolderTreeNode>();
                child->name = defaultLabel;
                child->path = defaultToken;
            }
            child->sessions.append(item);
            continue;
        }
        const QStringList parts = folderPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        FolderTreeNode* cur = &rootNode;
        QString acc;
        for (const QString& seg : parts) {
            acc = acc.isEmpty() ? seg : (acc + QLatin1Char('/') + seg);
            auto& child = cur->children[seg];
            if (!child) {
                child = std::make_unique<FolderTreeNode>();
                child->name = seg;
                child->path = acc;
            }
            cur = child.get();
        }
        cur->sessions.append(item);
    }

    const bool singleDefault = (rootNode.children.size() == 1
                                && rootNode.children.count(defaultToken) == 1
                                && rootNode.children[defaultToken]->children.empty());
    emitTreeRows(rootNode, 0, singleDefault, !sessionSearchText_.trimmed().isEmpty(),
                 collapsedFolders_, flatIdx, savedTreeRows_);

    if (!hasSelectedSession()) {
        if (!filteredAutoSessions_.isEmpty()) {
            selectedSessionGroup_ = QStringLiteral("auto");
            selectedSessionIndex_ = 0;
        } else if (!filteredSavedSessions_.isEmpty()) {
            selectedSessionGroup_ = QStringLiteral("saved");
            selectedSessionIndex_ = 0;
        } else {
            selectedSessionGroup_.clear();
            selectedSessionIndex_ = 0;
        }
    }

    syncUiState();
    emit sessionsChanged();
}

void HomePageWidget::syncUiState()
{
    if (!isVisible()) {
        uiSyncDirty_ = true;
        return;
    }
    uiSyncDirty_ = false;
    const QVariantMap entry = selectedSessionEntry();
    const bool hasSel = !entry.isEmpty();
    if (sessionRail_) {
        sessionRail_->updateData(savedFolders_, selectedFolderFilter_,
                                 filteredAutoSessions_, filteredSavedSessions_,
                                 savedTreeRows_, totalAutoCount_, totalSavedCount_,
                                 selectedSessionGroup_, selectedSessionIndex_,
                                 entry, hasSel);
    }
    if (detailCard_) {
        detailCard_->setSelection(selectedSessionGroup_, selectedSessionIndex_, entry, hasSel);
        detailCard_->setVisible(hasSel || totalAutoCount_ > 0 || totalSavedCount_ > 0);
    }
}

void HomePageWidget::refreshHeaderIcons()
{
    const apptheme::Tokens tk = apptheme::tokens(apptheme::isDark());
    if (clipboardBtn_) {
        clipboardBtn_->setIcon(apptheme::icon(apptheme::IconId::Clipboard, tk.textPrimary));
    }
    const QString mode = workspace_ ? workspace_->themeMode() : QStringLiteral("system");
    auto setThemeIcon = [&](QPushButton* btn, apptheme::IconId id, const QString& m) {
        if (!btn) return;
        const bool active = (mode == m);
        btn->setIcon(apptheme::icon(id, active ? tk.accent : tk.textSecondary));
    };
    setThemeIcon(themeSystemBtn_, apptheme::IconId::Monitor, QStringLiteral("system"));
    setThemeIcon(themeLightBtn_, apptheme::IconId::Sun, QStringLiteral("light"));
    setThemeIcon(themeDarkBtn_, apptheme::IconId::Moon, QStringLiteral("dark"));
}

void HomePageWidget::syncThemeButtons()
{
    const QString mode = workspace_ ? workspace_->themeMode() : QStringLiteral("system");
    if (themeSystemBtn_) themeSystemBtn_->setChecked(mode == QLatin1String("system"));
    if (themeLightBtn_) themeLightBtn_->setChecked(mode == QLatin1String("light"));
    if (themeDarkBtn_) themeDarkBtn_->setChecked(mode == QLatin1String("dark"));
}

void HomePageWidget::applyTheme()
{
    syncThemeButtons();
    refreshHeaderIcons();
    if (sessionRail_) sessionRail_->applyTheme();
    if (dropZone_) dropZone_->applyTheme();
    if (detailCard_) detailCard_->applyTheme();
    for (QWidget* w : primaryCards_) w->update();
    for (QWidget* w : secondaryTiles_) w->update();
    update();
    emit themeUpdated();
}

void HomePageWidget::keyPressEvent(QKeyEvent* event)
{
    if (!event) {
        QWidget::keyPressEvent(event);
        return;
    }
    if ((event->key() == Qt::Key_F && (event->modifiers() & Qt::ControlModifier))
        || event->matches(QKeySequence::Find)) {
        if (sessionRail_) sessionRail_->focusSearch();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape && !sessionSearchText_.isEmpty()) {
        setSessionSearchText(QString());
        event->accept();
        return;
    }
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        && hasSelectedSession()) {
        openSelectedHomeSession();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void HomePageWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    const int railW = qBound(232, static_cast<int>(width() * 0.23), 272);
    if (sessionRail_ && sessionRail_->width() != railW) {
        sessionRail_->setFixedWidth(railW);
    }
    const int contentW = qMax(260, qMin(width() - railW - 48, 980));
    rebuildGridsForWidth(contentW);
}

void HomePageWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (sessionsDirty_) {
        const bool allowDiskRead = initialShowDone_;
        initialShowDone_ = true;
        refreshSessions(allowDiskRead);
    } else if (uiSyncDirty_) {
        initialShowDone_ = true;
        syncUiState();
    } else {
        initialShowDone_ = true;
    }
}
