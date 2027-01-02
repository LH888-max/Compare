#ifndef HOMESESSIONRAIL_H
#define HOMESESSIONRAIL_H

#include <QFrame>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class QAction;
class QEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QVBoxLayout;
class QWidget;

struct HomeSessionTreeRow {
    QString kind; // "section", "folder", "session"
    QString label;
    QString name;
    QString path;
    int depth = 0;
    int count = 0;
    int ownRuleCount = 0;
    int effectiveRuleCount = 0;
    bool expanded = true;
    int flatIndex = -1;
    bool pinnedRow = false;
    QVariantMap entry;
};

class HomeSessionRail final : public QFrame {
    Q_OBJECT

public:
    explicit HomeSessionRail(QWidget* parent = nullptr);

    void setSearchText(const QString& text);
    void focusSearch();
    void updateData(const QStringList& savedFolders,
                    const QString& selectedFolderFilter,
                    const QVariantList& filteredAutoSessions,
                    const QVariantList& filteredSavedSessions,
                    const QList<HomeSessionTreeRow>& treeRows,
                    int totalAutoCount,
                    int totalSavedCount,
                    const QString& selectedGroup,
                    int selectedIndex,
                    const QVariantMap& selectedEntry,
                    bool hasSelection);
    void applyTheme();

signals:
    void searchTextEdited(const QString& text);
    void folderFilterSelected(const QString& folder);
    void folderExpandedToggled(const QString& folderPath);
    void folderBatchOpenRequested(const QString& folderPath);
    void createFolderRequested(const QString& parentPath);
    void renameFolderRequested(const QString& folderPath);
    void deleteFolderRequested(const QString& folderPath);
    void editFolderRulesRequested(const QString& folderPath);
    void sessionDroppedOnFolder(int sourceIndex, const QString& folderPath);
    void folderDroppedOnFolder(const QString& sourceFolderPath, const QString& targetFolderPath);
    void sessionSelected(const QString& group, int index);
    void sessionOpened(const QString& group, int sourceIndex);
    void openSelectedRequested();
    void pinSessionRequested(int sourceIndex);
    void assignFolderRequested(int sourceIndex);
    void sessionInheritRulesToggled(int sourceIndex, bool inherit);
    void utilityActivated(const QString& workflowId);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void rebuildFolderFilterBar(const QStringList& savedFolders, const QString& selectedFilter);
    void rebuildAutoList(const QVariantList& items,
                         const QString& selectedGroup,
                         int selectedIndex);
    void rebuildSavedTree(const QList<HomeSessionTreeRow>& rows,
                          const QVariantList& filteredSavedSessions,
                          const QString& selectedGroup,
                          const QVariantMap& selectedEntry,
                          bool hasSelection);
    void refreshUtilityIcons();

    QLineEdit* searchEdit_ = nullptr;
    QAction* searchIconAction_ = nullptr;
    QScrollArea* scrollArea_ = nullptr;

    QLabel* autoEmptyLabel_ = nullptr;
    QWidget* autoListWidget_ = nullptr;
    QVBoxLayout* autoListLayout_ = nullptr;

    QPushButton* newFolderBtn_ = nullptr;
    QPushButton* pinBtn_ = nullptr;
    QPushButton* folderBtn_ = nullptr;
    QWidget* folderFilterBar_ = nullptr;
    QLabel* savedEmptyLabel_ = nullptr;
    QWidget* savedListWidget_ = nullptr;
    QVBoxLayout* savedListLayout_ = nullptr;

    QPushButton* settingsBtn_ = nullptr;
    QPushButton* helpBtn_ = nullptr;
    QPushButton* aboutBtn_ = nullptr;

    QString lastAutoSignature_;
    QString lastSavedSignature_;
    QString lastFolderFilterSignature_;
    int selectedSavedSourceIndex_ = -1;
};

#endif // HOMESESSIONRAIL_H
