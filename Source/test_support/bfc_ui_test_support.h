#ifndef BFC_UI_TEST_SUPPORT_H
#define BFC_UI_TEST_SUPPORT_H

#include <QString>
#include <QTemporaryDir>

#include <memory>

class QApplication;
class QWidget;
class IWorkflowPage;

namespace bfctest {

class ScopedSettingsSandbox final {
public:
    ScopedSettingsSandbox();
    ~ScopedSettingsSandbox();

    ScopedSettingsSandbox(const ScopedSettingsSandbox&) = delete;
    ScopedSettingsSandbox& operator=(const ScopedSettingsSandbox&) = delete;

    bool isValid() const;
    QString settingsDirPath() const;

private:
    QTemporaryDir dir_;
};

class BfcUiTestApp final {
public:
    BfcUiTestApp(int& argc, char** argv, bool applyProductionTheme = true);
    ~BfcUiTestApp();

    BfcUiTestApp(const BfcUiTestApp&) = delete;
    BfcUiTestApp& operator=(const BfcUiTestApp&) = delete;

    QApplication& app();
    bool isValid() const;
    QString settingsDirPath() const;

    static void applyProductionStyle(QApplication& app, bool dark = false);

private:
    ScopedSettingsSandbox sandbox_;
    std::unique_ptr<QApplication> app_;
};

struct PageContractOptions {
    bool checkCtrlWheelZoom = true;
    bool expectZoomable = true;
    bool checkSessionRoundTrip = true;
    bool checkPreferencesRefresh = true;
};

bool verifyWorkflowPageContract(QWidget* pageWidget,
                                IWorkflowPage* page,
                                QString* failureReason = nullptr,
                                const PageContractOptions& options = {});

} // namespace bfctest

#endif // BFC_UI_TEST_SUPPORT_H
