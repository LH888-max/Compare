#ifndef SETTINGSINTEGRATIONPAGE_H
#define SETTINGSINTEGRATIONPAGE_H

#include <QWidget>

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;

class SettingsIntegrationPage : public QWidget {
    Q_OBJECT

public:
    explicit SettingsIntegrationPage(QWidget* parent = nullptr);

    void refreshGitStatus();

signals:
    void bundleImported();

private slots:
    void configureGitDiff();
    void configureGitMerge();
    void configureGitBoth();
    void removeGitConfig();
    void updateSnippetPreview();
    void copySnippet();
    void exportConfigBundle();
    void importConfigBundle();

private:
    QString currentExePath() const;

    QLabel* gitStatusLabel_ = nullptr;
    QLabel* gitDetailLabel_ = nullptr;
    QPushButton* gitDiffBtn_ = nullptr;
    QPushButton* gitMergeBtn_ = nullptr;
    QPushButton* gitBothBtn_ = nullptr;
    QPushButton* gitRemoveBtn_ = nullptr;
    QComboBox* snippetToolCombo_ = nullptr;
    QPlainTextEdit* snippetPreview_ = nullptr;
    QPushButton* copySnippetBtn_ = nullptr;
    QPushButton* exportBundleBtn_ = nullptr;
    QPushButton* importBundleBtn_ = nullptr;
    QLabel* bundleStatusLabel_ = nullptr;
};

#endif // SETTINGSINTEGRATIONPAGE_H
