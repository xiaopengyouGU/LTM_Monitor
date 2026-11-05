#ifndef API_WORKER_H
#define API_WORKER_H

#include <QObject>

#include "api_manager.h"

class ApiWorker : public QObject
{
    Q_OBJECT
public:
    explicit ApiWorker(QObject *parent = nullptr);
    ~ApiWorker() override;

signals:
    void serverStarted(bool success, const QString &message, quint16 port);
    void dataDropped(quint64 total);
    void channelBatchReceived(int firstChannel,
                              const QList<double> &values);

public slots:
    void start(const ApiConfig &config);
    void stop();
    void appendChannelData(const QList<ChannelData> &data);

private:
    Q_DISABLE_COPY(ApiWorker)
    class Private;
    Private *pimpl = nullptr;
};

#endif // API_WORKER_H
