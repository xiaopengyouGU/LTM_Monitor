#ifndef API_MANAGER_PRIVATE_H
#define API_MANAGER_PRIVATE_H

#include <QObject>
#include <QThread>

#include "api_manager.h"
#include "api_worker.h"

class ApiManager::Private : public QObject
{
    Q_OBJECT
public:
    explicit Private(ApiManager *owner, const ApiConfig &config);
    ~Private() override;

    void start();
    void stop();
    void appendChannelData(const QList<ChannelData> &data);
    void setTransportState(const QString &transport, bool online,
                           const QString &message);
    void setSerialPorts(const QStringList &ports);
    void appendTransportEvent(ApiTransportEvent event);
    bool isRunning() const { return listening; }
    quint16 listenPort() const { return port; }

signals:
    void startWorker(const ApiConfig &config);
    void channelBatch(const QList<ChannelData> &data);
    void transportStateChanged(const QString &transport, bool online,
                               const QString &message);
    void serialPortsUpdated(const QStringList &ports);
    void transportEventAdded(ApiTransportEvent event);

private slots:
    void do_serverStarted(bool success, const QString &message, quint16 port);
    void do_dataDropped(quint64 total);
    void do_channelBatchReceived(int firstChannel, const QList<double> &values);

private:
    ApiManager *owner = nullptr;
    ApiConfig config;
    QThread *thread = nullptr;
    ApiWorker *worker = nullptr;
    bool listening = false;
    quint16 port = 0;
};

#endif // API_MANAGER_PRIVATE_H
