#ifndef HELPDIALOG_H
#define HELPDIALOG_H

#include <QDialog>

class QTabWidget;

class HelpDialog : public QDialog {
    Q_OBJECT

public:
    enum Page {
        QuickStartPage = 0,
        FeaturesPage = 1,
        ShortcutsAndCliPage = 2,
        LargeFilesAndLimitsPage = 3,
        SoftwareInformationPage = 4
    };

    explicit HelpDialog(Page page, QWidget* parent = 0);

    static QString softwareInformationText();

private slots:
    void copySoftwareInformation();
    void saveDiagnosticReport();

private:
    QTabWidget* tabs_;
};

#endif // HELPDIALOG_H
