#ifndef HELPDIALOG_H
#define HELPDIALOG_H

#include "helpcontent.h"

#include <QDialog>
#include <QString>
#include <QVector>

class QEvent;
class QLabel;
class QLineEdit;
class QListView;
class QModelIndex;
class QSortFilterProxyModel;
class QStandardItemModel;
class QTabWidget;
class QTextBrowser;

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

    explicit HelpDialog(Page page, QWidget* parent = nullptr);

    static HelpDialog* openPage(Page page, QWidget* owner = nullptr, const QString& anchor = QString());
    static HelpDialog* openForWorkflow(const QString& workflowId, QWidget* owner = nullptr);
    static QString softwareInformationText();

    void navigateTo(int chapterIndex, const QString& anchor = QString());
    int currentChapterIndex() const;

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void copySoftwareInformation();
    void saveDiagnosticReport();
    void onSearchTextChanged(const QString& query);
    void onNavCurrentChanged(const QModelIndex& current);

private:
    void refreshContent(bool force = false);
    void applySearchHighlight(const QString& query);
    void syncNavSelection(int chapterIndex);

    QVector<helpcontent::Chapter> chapters_;
    QLineEdit* searchEdit_ = nullptr;
    QLabel* searchHintLabel_ = nullptr;
    QListView* navView_ = nullptr;
    QStandardItemModel* navModel_ = nullptr;
    QSortFilterProxyModel* navProxy_ = nullptr;
    QTabWidget* tabs_ = nullptr;
    QVector<QTextBrowser*> browsers_;
    bool lastRenderedDark_ = false;
    bool syncingSelection_ = false;
};

#endif // HELPDIALOG_H
