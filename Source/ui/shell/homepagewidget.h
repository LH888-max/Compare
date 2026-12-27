#ifndef HOMEPAGEWIDGET_H
#define HOMEPAGEWIDGET_H

#include "homesessionrail.h"

#include <QColor>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QWidget>

class CompareWindow;
class HomeDropZone;
class HomeSessionDetailCard;
class QGridLayout;
class QKeyEvent;
class QLabel;
class QPushButton;
class QResizeEvent;
class QScrollArea;

class HomePageWidget final : public QWidget {
    Q_OBJECT
    Q_PROPERTY(int workflowCount READ workflowCount CONSTANT)
    Q_PROPERTY(QString workflowIds READ workflowIds CONSTANT)
    Q_PROPERTY(QString versionText READ versionText CONSTANT)
    Q_PROPERTY(int savedSessionCount READ savedSessionCount NOTIFY sessionsChanged)
    Q_PROPERTY(int autoSavedSessionCount READ autoSavedSessionCount NOTIFY sessionsChanged)
    Q_PROPERTY(bool darkMode READ isDarkMode NOTIFY themeUpdated)
    Q_PROPERTY(QColor bgCanvas READ bgCanvas NOTIFY themeUpdated)
    Q_PROPERTY(QColor bgCard READ bgCard NOTIFY themeUpdated)
    Q_PROPERTY(QColor bgRail READ bgRail NOTIFY themeUpdated)
    Q_PROPERTY(QColor borderHairline READ borderHairline NOTIFY themeUpdated)
    Q_PROPERTY(QColor textPrimary READ textPrimary NOTIFY themeUpdated)
    Q_PROPERTY(QString sessionSearchText READ sessionSearchText WRITE setSessionSearchText NOTIFY sessionsChanged)
    Q_PROPERTY(QString selectedSessionGroup READ selectedSessionGroup NOTIFY selectionChanged)
    Q_PROPERTY(int selectedSessionIndex READ selectedSessionIndex NOTIFY selectionChanged)

public:
    explicit HomePageWidget(CompareWindow* workspace, QWidget* parent = nullptr);

    int workflowCount() const;
    QString workflowIds() const;
    QString versionText() const;
    int savedSessionCount() const;
    int autoSavedSessionCount() const;
    bool isDarkMode() const;
    QColor bgCanvas() const;
    QColor bgCard() const;
    QColor bgRail() const;
    QColor borderHairline() const;
    QColor textPrimary() const;

    QString sessionSearchText() const;
    void setSessionSearchText(const QString& text);
    QString selectedSessionGroup() const;
    int selectedSessionIndex() const;

    Q_INVOKABLE void selectHomeSession(const QString& group, int index);
    void applyTheme();
    void refreshSessions(bool allowDiskRead = true);

signals:
    void workflowActivated(const QString& workflowId);
    void sessionsChanged();
    void selectionChanged();
    void themeUpdated();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    bool sessionMatches(const QVariantMap& entry) const;
    QVariantMap selectedSessionEntry() const;
    bool hasSelectedSession() const;
    void openSelectedHomeSession();
    void activateWorkflow(const QString& workflowId);
    void rebuildGridsForWidth(int contentWidth);
    void refreshHeaderIcons();
    void syncThemeButtons();
    void syncUiState();

    CompareWindow* workspace_ = nullptr;
    HomeSessionRail* sessionRail_ = nullptr;
    QScrollArea* primaryScroll_ = nullptr;
    QWidget* centeredCol_ = nullptr;
    QLabel* brandIconLabel_ = nullptr;
    QPushButton* clipboardBtn_ = nullptr;
    QPushButton* themeSystemBtn_ = nullptr;
    QPushButton* themeLightBtn_ = nullptr;
    QPushButton* themeDarkBtn_ = nullptr;
    HomeDropZone* dropZone_ = nullptr;
    QWidget* primaryGridHost_ = nullptr;
    QGridLayout* primaryGrid_ = nullptr;
    QWidget* secondaryGridHost_ = nullptr;
    QGridLayout* secondaryGrid_ = nullptr;
    HomeSessionDetailCard* detailCard_ = nullptr;

    QList<QWidget*> primaryCards_;
    QList<QWidget*> secondaryTiles_;
    int lastPrimaryCols_ = 0;
    int lastSecondaryCols_ = 0;
    bool uiSyncDirty_ = false;
    bool sessionsDirty_ = false;
    bool initialShowDone_ = false;

    QString sessionSearchText_;
    QString selectedFolderFilter_;
    QHash<QString, bool> collapsedFolders_;
    QVariantList filteredAutoSessions_;
    QVariantList filteredSavedSessions_;
    QStringList savedFolders_;
    QList<HomeSessionTreeRow> savedTreeRows_;
    int totalAutoCount_ = 0;
    int totalSavedCount_ = 0;
    QString selectedSessionGroup_;
    int selectedSessionIndex_ = 0;
};

#endif // HOMEPAGEWIDGET_H
