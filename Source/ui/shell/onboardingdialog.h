#ifndef BFC_ONBOARDINGDIALOG_H
#define BFC_ONBOARDINGDIALOG_H

#include <QDialog>
#include <QString>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QToolButton;
class SegmentedGroup;

namespace comparetask {
class AsyncTaskHost;
}

// Single-screen optional first-run onboarding dialog (appearance, language,
// and optional Windows Explorer / Git integration).
class OnboardingDialog final : public QDialog {
    Q_OBJECT

public:
    explicit OnboardingDialog(QWidget* parent = nullptr);
    ~OnboardingDialog() override;

    bool languageChanged() const { return languageChanged_; }

private:
    void applySelectedTheme(const QString& modeKey);
    void onFinishClicked();
    void runOptionalIntegrations(bool installExplorer, bool installGit, const QString& targetLang);

    SegmentedGroup* themeGroup_ = nullptr;
    QToolButton* systemBtn_ = nullptr;
    QToolButton* lightBtn_ = nullptr;
    QToolButton* darkBtn_ = nullptr;
    QComboBox* languageCombo_ = nullptr;
    QCheckBox* explorerCheck_ = nullptr;
    QCheckBox* gitCheck_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QPushButton* skipBtn_ = nullptr;
    QPushButton* startBtn_ = nullptr;
    comparetask::AsyncTaskHost* taskHost_ = nullptr;
    QString initialLanguage_;
    bool languageChanged_ = false;
};

#endif // BFC_ONBOARDINGDIALOG_H
