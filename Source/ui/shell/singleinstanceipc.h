#ifndef SINGLEINSTANCEIPC_H
#define SINGLEINSTANCEIPC_H

#include <QObject>
#include <QString>
#include <QStringList>

class SingleInstanceIpc final : public QObject {
    Q_OBJECT

public:
    explicit SingleInstanceIpc(QObject* parent = nullptr);
    ~SingleInstanceIpc() override;

    SingleInstanceIpc(const SingleInstanceIpc&) = delete;
    SingleInstanceIpc& operator=(const SingleInstanceIpc&) = delete;

    static bool tryForwardToExisting(const QString& mode, const QStringList& args);
    bool startListening();
    void stopListening();

signals:
    void requestReceived(const QString& mode, const QStringList& args);

private:
    void* messageHwnd_ = nullptr;
};

#endif // SINGLEINSTANCEIPC_H
