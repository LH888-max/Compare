#ifndef HELPDIALOG_H
#define HELPDIALOG_H

#include "helpcontent.h"

#include <QDialog>
#include <QString>
#include <QTextCursor>
#include <QVector>

class QEvent;
class QLabel;
class QLineEdit;
class QModelIndex;
class QSortFilterProxyModel;
class QSplitter;
class QStandardItemModel;
class QTextBrowser;
class QToolButton;
class QTreeView;
class QUrl;

class HelpDialog : public QDialog {
    Q_OBJECT

public:
    enum Page {
        QuickStartPage = 0,
        FolderPage = 1,
        TextPage = 2,
        TablePage = 3,
        BinaryAndImagePage = 4,
        SpecialFormatsPage = 5,
        ShortcutsAndCliPage = 6,
        SoftwareInformationPage = 7,
        FeaturesPage = QuickStartPage,
        LimitsPage = ShortcutsAndCliPage
    };

    explicit HelpDialog(Page page = QuickStartPage, QWidget* parent = nullptr);
    explicit HelpDialog(const QString& topicId, QWidget* parent = nullptr);

    static HelpDialog* openTopic(const QString& topicId,
                                 const QString& anchor = QString(),
                                 QWidget* owner = nullptr);
    static HelpDialog* openPage(Page page, QWidget* owner = nullptr, const QString& anchor = QString());
    static HelpDialog* openForWorkflow(const QString& workflowId, QWidget* owner = nullptr);
    static HelpDialog* activeInstance();
    static void installGlobalHelpRouter();
    static QString topicIdForPage(Page page);
    static QString softwareInformationText();

    void navigateToTopic(const QString& topicId,
                         const QString& anchor = QString(),
                         bool recordHistory = true);
    void navigateTo(int topicIndex, const QString& anchor = QString());

    QString currentTopicId() const;
    int currentTopicIndex() const;
    int currentChapterIndex() const;
    int topicCount() const;
    int volumeCount() const;
    bool canGoBack() const;
    bool canGoForward() const;
    int contentZoomPercent() const;

public slots:
    void goBack();
    void goForward();
    void goHome();
    void printCurrentTopic();
    void openFindBar();
    void closeFindBar();
    void findNext();
    void findPrevious();
    void zoomInContent();
    void zoomOutContent();
    void resetZoom();

protected:
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void copySoftwareInformation();
    void saveDiagnosticReport();
    void onSearchTextChanged(const QString& query);
    void onFindTextChanged(const QString& query);
    void onNavCurrentChanged(const QModelIndex& current);
    void onAnchorClicked(const QUrl& url);

private:
    struct HistoryEntry {
        QString topicId;
        QString anchor;
    };

    void initUi(const QString& initialTopicId);
    void buildNavigationTree();
    void renderCurrentTopic(const QString& anchor, bool preserveScroll);
    void refreshContent(bool force = false);
    void applySearchHighlight(const QString& query);
    void rebuildFindMatches(bool jumpToFirst);
    void applyFindHighlights();
    void stepFindMatch(int delta);
    void setZoomSteps(int steps);
    void updateZoomIndicator();
    void syncNavSelection(const QString& topicId);
    void updateHistoryButtons();
    void pushHistory(const QString& topicId, const QString& anchor);

    QVector<helpcontent::Volume> volumes_;
    QVector<helpcontent::Topic> topics_;
    QToolButton* backButton_ = nullptr;
    QToolButton* forwardButton_ = nullptr;
    QToolButton* homeButton_ = nullptr;
    QToolButton* findButton_ = nullptr;
    QToolButton* zoomResetButton_ = nullptr;
    QToolButton* printButton_ = nullptr;
    QSplitter* splitter_ = nullptr;
    QLineEdit* searchEdit_ = nullptr;
    QLabel* searchHintLabel_ = nullptr;
    QTreeView* navView_ = nullptr;
    QStandardItemModel* navModel_ = nullptr;
    QSortFilterProxyModel* navProxy_ = nullptr;
    QWidget* findBar_ = nullptr;
    QLineEdit* findEdit_ = nullptr;
    QLabel* findCountLabel_ = nullptr;
    QToolButton* findPrevButton_ = nullptr;
    QToolButton* findNextButton_ = nullptr;
    QToolButton* findCloseButton_ = nullptr;
    QVector<QTextCursor> findMatches_;
    int findMatchIndex_ = -1;
    QTextBrowser* browser_ = nullptr;
    QString currentTopicId_;
    QString currentAnchor_;
    QVector<HistoryEntry> history_;
    int historyIndex_ = -1;
    int zoomSteps_ = 0;
    bool lastRenderedDark_ = false;
    bool syncingSelection_ = false;
};

#endif // HELPDIALOG_H
