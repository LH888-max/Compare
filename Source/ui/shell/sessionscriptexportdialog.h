#ifndef BFC_SESSIONSCRIPTEXPORTDIALOG_H
#define BFC_SESSIONSCRIPTEXPORTDIALOG_H

#include "scriptengine.h"

#include <QDialog>
#include <QJsonObject>
#include <QString>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

class SessionScriptExportDialog : public QDialog {
    Q_OBJECT

public:
    SessionScriptExportDialog(const QString& workflowId,
                              const QString& sessionTitle,
                              const QJsonObject& sessionState,
                              QWidget* parent = nullptr);

    QString generatedScript() const;
    QString generatedCliCommand() const;
    QString savedScriptPath() const { return savedPath_; }

private:
    void rebuildPreview();
    void copyScriptToClipboard();
    void copyCliToClipboard();
    void saveScriptToFile();
    scriptengine::ScriptExportOptions currentOptions() const;

    QString workflowId_;
    QString sessionTitle_;
    QJsonObject sessionState_;
    QString savedPath_;

    QComboBox* modeCombo_ = nullptr;
    QLineEdit* reportOutputEdit_ = nullptr;
    QCheckBox* paramPathsCheck_ = nullptr;
    QCheckBox* dryRunCheck_ = nullptr;
    QPlainTextEdit* scriptEdit_ = nullptr;
    QLineEdit* cliEdit_ = nullptr;
    QLabel* feedbackLabel_ = nullptr;
    QPushButton* copyCliBtn_ = nullptr;
    QPushButton* copyScriptBtn_ = nullptr;
    QPushButton* saveBtn_ = nullptr;
    QPushButton* closeBtn_ = nullptr;
};

#endif // BFC_SESSIONSCRIPTEXPORTDIALOG_H
