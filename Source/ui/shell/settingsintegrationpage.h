#ifndef SETTINGSINTEGRATIONPAGE_H
#define SETTINGSINTEGRATIONPAGE_H

#include <QWidget>

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QShowEvent;

namespace comparetask { class AsyncTaskHost; }

class SettingsIntegrationPage : public QWidget {
    Q_OBJECT

public:
    explicit SettingsIntegrationPage(QWidget* parent = nullptr);

    void refreshGitStatus();
    void refreshPortableStatus();
    void refreshConverterSummary();

signals:
    void bundleImported();

protected:
    void showEvent(QShowEvent* event) override;

private slots:
    void configureGitDiff();
    void configureGitMerge();
    void configureGitBoth();
    void removeGitConfig();
    void runExplorerIntegration(const QString& action, const QString& mode);
    void updateSnippetPreview();
    void copySnippet();
    void manageExternalConverters();
    void exportConfigBundle();
    void importConfigBundle();

private:
    QString currentExePath() const;
    QString resolveExplorerScriptPath() const;

    QLabel* portableStatusLabel_ = nullptr;
    QLabel* portableDetailLabel_ = nullptr;
    QPushButton* openPortableDirBtn_ = nullptr;
    QLabel* gitStatusLabel_ = nullptr;
    QLabel* gitDetailLabel_ = nullptr;
    QPushButton* gitDiffBtn_ = nullptr;
    QPushButton* gitMergeBtn_ = nullptr;
    QPushButton* gitBothBtn_ = nullptr;
    QPushButton* gitRemoveBtn_ = nullptr;
    QLabel* explorerStatusLabel_ = nullptr;
    QPushButton* explorerClassicBtn_ = nullptr;
    QPushButton* explorerWin11Btn_ = nullptr;
    QPushButton* explorerRemoveBtn_ = nullptr;
    QComboBox* snippetToolCombo_ = nullptr;
    QPlainTextEdit* snippetPreview_ = nullptr;
    QPushButton* copySnippetBtn_ = nullptr;
    QLabel* snippetStatusLabel_ = nullptr;
    QPushButton* exportBundleBtn_ = nullptr;
    QPushButton* importBundleBtn_ = nullptr;
    QLabel* bundleStatusLabel_ = nullptr;
    QLabel* converterSummaryLabel_ = nullptr;
    QPushButton* manageConvertersBtn_ = nullptr;
    comparetask::AsyncTaskHost* gitTaskHost_ = nullptr;
    comparetask::AsyncTaskHost* explorerTaskHost_ = nullptr;
    bool gitInspectedOnce_ = false;
};

#endif // SETTINGSINTEGRATIONPAGE_H
