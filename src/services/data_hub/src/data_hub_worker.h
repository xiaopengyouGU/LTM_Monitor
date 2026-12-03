#ifndef DATA_HUB_WORKER_H
#define DATA_HUB_WORKER_H

#include <cstdint>
#include <QObject>

#include "canfd.h"
#include "data_hub_types.h"

// 应用数据服务：在工作线程完成协议解析、数据分发和统一发送路由。
class DATA_HUB_EXPORT DHubWorker : public QObject
{
    Q_OBJECT
public:
    explicit DHubWorker(QObject *parent = nullptr);
    ~DHubWorker() override;

    void clearCanfd();
    void setUpgradeMode(bool active);
    void publishChannelBatch(int firstChannel, const QList<double> &values);
    void publishChannelSamples(const QString &sourceId,
                               int firstChannel,
                               int channelCount,
                               const QList<double> &times,
                               const QList<double> &values);
    void publishConsoleText(const QString &text);
    void sendLtm(uint8_t type, const QByteArray &data);
    void initialize();
    void shutdown();

    void openSerial(const DHubSerialConfig &config);
    void closeSerial();
    void openCanfd(const DHubCanfdConfig &config);
    void closeCanfd();
    QList<DHubCanfdControllerInfo> canfdControllers() const;
    void rescanCanfdControllers();
    void openEthernet(const DHubEthernetConfig &config);
    void closeEthernet();
    void setCanfdTableVisible(bool visible);
    void sendStart();
    void sendStop();
    void sendReset();
    void sendText(const QByteArray &data);
    void sendTarget(const QByteArray &data);
    void sendRawSerial(const QByteArray &data);
    void sendPidParameters(const QByteArray &data);
    void sendPidPeriod(const QByteArray &data);
    void sendCanfdBatch(const DHubCanfdFrame &frame, int count,
                        int intervalMs, bool idIncrease);
    void stopCanfdSend();
    void startPeriodSendText(const QByteArray &data, int intervalMs);
    void stopPeriodSend();
    void setSerialProtocol(int protocol);

public slots:
    void do_serialDataUpdated(const QByteArray &bytes);
    void do_ethernetDataUpdated(const QByteArray &bytes);
    void do_canfdDataUpdated(const QList<CanfdFrame> &frames);
    void do_canfdFramesSent(const QList<CanfdFrame> &frames);

signals:
    void serialOpened(bool success, const QString &message);
    void serialClosed();
    void serialPortsChanged(const QStringList &ports);
    void canfdOpened(bool success, const QString &message);
    void canfdClosed();
    void canfdError(const QString &message);
    void canfdOnlineChanged(bool online);
    void canfdBusError(quint32 errorCode, int channel);
    void canfdControllersChanged(
        const QList<DHubCanfdControllerInfo> &controllers);
    void canfdDropped(int dropped, quint64 total);
    void ethernetOpened(bool success, const QString &message);
    void ethernetClosed();
    void ethernetError(const QString &message);
    void ethernetOnlineChanged(bool online);
    void serialUserDataReceived(const QByteArray &data);
    void textOrCommandReceived(DHubMessageType type, const QString &text,
                               const QByteArray &data);
    void canfdRawFramesReceived(const QList<DHubCanfdFrame> &frames);
    void canfdRowsReceived(const QList<DHubCanfdFrameRow> &rows);
    void canfdRowsSent(const QList<DHubCanfdFrameRow> &rows);
    void channelDataReady(const QList<ChannelData> &data);
    void consoleTextReady(const QString &text);
    void channelActualChanged(const QList<double> &values);
    void pidActualChanged();
    void pidValuesChanged(const QList<double> &values);

private:
    void connectTransports();
    void notifySerialOpened(bool success, const QString &message);
    void notifySerialClosed();
    void notifySerialPortsChanged(const QStringList &ports);
    void notifyCanfdOpened(bool success, const QString &message);
    void notifyCanfdClosed();
    void notifyCanfdError(const QString &message);
    void notifyCanfdOnlineChanged(bool online);
    void notifyCanfdBusError(quint32 errorCode, int channel);
    void notifyCanfdControllersChanged(
        const QList<DHubCanfdControllerInfo> &controllers);
    void notifyEthernetOpened(bool success, const QString &message);
    void notifyEthernetClosed();
    void notifyEthernetError(const QString &message);

    class Private;
    Private *pimpl = nullptr;
};

#endif // DATA_HUB_WORKER_H
