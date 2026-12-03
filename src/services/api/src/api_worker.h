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
    void channelSamplesReceived(const QString &sourceId, int firstChannel,
                                int channelCount,
                                const QList<double> &times,
                                const QList<double> &values);
    // 串口操作
    void serialOpenRequested(const DHubSerialConfig &config);
    void serialCloseRequested();
    void serialSendRequested(const QByteArray &data);
    void serialProtocolRequested(int protocol);
    void serialPeriodSendRequested(const QByteArray &data, int intervalMs);
    void serialStopPeriodSendRequested();
    // CANFD 操作
    void canfdOpenRequested(const DHubCanfdConfig &config);
    void canfdCloseRequested();
    void canfdSendRequested(const DHubCanfdFrame &frame, int count,
                            int intervalMs, bool idIncrease);
    void canfdStopSendRequested();
    // Ethernet 操作
    void ethernetOpenRequested(const DHubEthernetConfig &config);
    void ethernetCloseRequested();
    // LTM 协议发送
    void ltmStartRequested();
    void ltmStopRequested();
    void ltmResetRequested();
    void ltmTextRequested(const QByteArray &data);
    void ltmTargetRequested(const QByteArray &data);
    void ltmPidParametersRequested(const QByteArray &data);
    void ltmPidPeriodRequested(const QByteArray &data);

public slots:
    void start(const ApiConfig &config);
    void stop();
    void appendChannelData(const QList<ChannelData> &data);
    void updateTransportState(const QString &transport, bool online, const QString &message);
    void updateSerialPorts(const QStringList &ports);
    void appendTransportEvent(ApiTransportEvent event);

private:
    Q_DISABLE_COPY(ApiWorker)
    class Private;
    Private *pimpl = nullptr;
};

#endif // API_WORKER_H
