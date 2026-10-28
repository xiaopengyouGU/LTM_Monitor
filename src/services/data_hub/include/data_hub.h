#ifndef DATA_HUB_H__
#define DATA_HUB_H__

#include <cstdint>

#include "canfd_frame_model.h"
#include "i_data_hub_service.h"

class ChartMap;
class SerialManager;
class CanfdManager;
class EthernetManager;
class ModbusMaster;

// 应用数据服务：在工作线程完成协议解析、通道映射和统一发送路由。
class DATA_HUB_EXPORT DataHub : public IDataHubService
{
    Q_OBJECT
public:
    explicit DataHub(QObject *parent = nullptr);
    ~DataHub() override;

    bool loadChartMap(const QString &filePath, QString *error = nullptr);
    ChartMap &chartMap();

    bool loadCanfdProtocol(const QString &filePath, QString *error = nullptr);
    void clearCanfd();
    void setUpgradeMode(bool active) override;
    void setSendChannels(SerialManager *serial, CanfdManager *canfd, EthernetManager *ethernet);
    void setSerialOnline(bool on);
    void setEthernetOnline(bool on);
    void sendLtm(uint8_t type, const QByteArray &data);
    void setModbusMaster(ModbusMaster *master);

    void openSerial(int port, int check, int stopBits, int dataBits, quint32 baud) override;
    void closeSerial() override;
    void openCanfd(const DataHubCanfdConfig &config) override;
    void closeCanfd() override;
    void openEthernet(const DataHubEthernetConfig &config) override;
    void closeEthernet() override;
    void sendStart() override;
    void sendStop() override;
    void sendReset() override;
    void sendText(const QByteArray &data) override;
    void sendTarget(const QByteArray &data) override;
    void sendPidParameters(const QByteArray &data) override;
    void sendPidPeriod(const QByteArray &data) override;
    void startPeriodSendText(const QByteArray &data, int intervalMs) override;
    void stopPeriodSend() override;
    void setSerialProtocol(int protocol) override;

public slots:
    void do_serialDataUpdated(const QByteArray &bytes);
    void do_ethernetDataUpdated(const QByteArray &bytes);
    void do_canfdDataUpdated(const QList<CanfdFrame> &frames);
    void do_canfdFramesSent(const QList<CanfdFrame> &frames);

    void notifySerialOpened(bool success, const QString &message);
    void notifySerialClosed();
    void notifySerialPortsChanged(const QStringList &ports);
    void notifyCanfdOpened(bool success, const QString &message);
    void notifyCanfdClosed();
    void notifyCanfdError(const QString &message);
    void notifyCanfdOnlineChanged(bool online);
    void notifyCanfdBusError(quint32 errorCode, int channel);
    void notifyEthernetOpened(bool success, const QString &message);
    void notifyEthernetClosed();
    void notifyEthernetError(const QString &message);

signals:
    void canfdRawReceived(const QList<CanfdFrame> &frames);
    void canfdRowsReceived(const QList<CanfdFrameRow> &rows);
    void canfdRowsSent(const QList<CanfdFrameRow> &rows);

private:
    class Private;
    Private *pimpl = nullptr;
};

#endif // DATA_HUB_H__
