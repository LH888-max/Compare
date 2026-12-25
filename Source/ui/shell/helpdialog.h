#ifndef HELPDIALOG_H
#define HELPDIALOG_H

#include <QDialog>

class QEvent;
class QTabWidget;
class QTextBrowser;

class HelpDialog : public QDialog {
    Q_OBJECT

public:
    enum Page {
        QuickStartPage = 0,
        FeaturesPage = 1,
        ShortcutsAndCliPage = 2,
        LimitsPage = 3,
        SoftwareInformationPage = 4
    };

    explicit HelpDialog(Page page, QWidget* parent = 0);

    static QString softwareInformationText();

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void copySoftwareInformation();
    void saveDiagnosticReport();

private:
    void refreshContent();

    QTabWidget* tabs_;
    QTextBrowser* quickStartBrowser_ = nullptr;
    QTextBrowser* shortcutsBrowser_ = nullptr;
    QTextBrowser* aboutBrowser_ = nullptr;
};

#endif // HELPDIALOG_H
