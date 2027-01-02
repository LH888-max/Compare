#ifndef BFC_EXTERNALCHANGEBANNER_H
#define BFC_EXTERNALCHANGEBANNER_H

#include <QFrame>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

class QLabel;
class QPushButton;

// Soft Apple-style top banner notifying that one or more loaded input files
// were modified externally when returning to the main window.
class ExternalChangeBanner final : public QFrame {
    Q_OBJECT

public:
    explicit ExternalChangeBanner(QWidget* parent = nullptr);

    void recordSnapshot(const QString& sessionId, const QStringList& paths);
    bool hasActualFileChanges(const QString& sessionId) const;
    bool checkSession(const QString& sessionId,
                      const QStringList& currentPaths,
                      bool hasUnsavedEdits);
    bool notifyLiveChanges(const QString& sessionId,
                           const QStringList& changedPaths,
                           bool hasUnsavedEdits);
    void clearSession(const QString& sessionId);
    void clearAll();
    void hideForSessionSwitch(const QString& activeSessionId);
    QString activeSessionId() const { return displayedSessionId_; }

signals:
    void reloadRequested(const QString& sessionId);

protected:
    void changeEvent(QEvent* event) override;

private:
    struct FileStamp {
        QString path;
        bool exists = false;
        bool isDir = false;
        qint64 size = -1;
        qint64 mtimeMs = 0;

        bool operator==(const FileStamp& other) const;
    };

    static QVector<FileStamp> captureStamps(const QStringList& paths);
    void dismissCurrent();

    QLabel* iconLabel_ = nullptr;
    QLabel* messageLabel_ = nullptr;
    QPushButton* reloadButton_ = nullptr;
    QPushButton* dismissButton_ = nullptr;
    QString displayedSessionId_;
    QVector<FileStamp> displayedChangedStamps_;
    QHash<QString, QVector<FileStamp>> baselines_;
    QHash<QString, QVector<FileStamp>> dismissed_;
};

#endif // BFC_EXTERNALCHANGEBANNER_H
