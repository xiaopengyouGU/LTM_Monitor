#ifndef DATA_HUB_H
#define DATA_HUB_H

#include <QObject>
#include <functional>

#include "data_hub_types.h"

using DHubConsoleInputHandler = std::function<bool(const QByteArray &)>;

// 应用唯一的数据服务边界：设备控制、数据分发与内部线程均封装于此。
class DATA_HUB_EXPORT DataHub : public QObject
{
    Q_OBJECT
public:
    explicit DataHub(QObject *parent = nullptr);
    ~DataHub() override;

    bool start(QString *error = nullptr);
    void stop();

public slots:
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
    void setUpgradeMode(bool active);
    void publishChannelBatch(int firstChannel, const QList<double> &values);
    void publishChannelSamples(const QString &sourceId,
                               int firstChannel,
                               int channelCount,
                               const QList<double> &times,
                               const QList<double> &values);
    void publishConsoleText(const QString &text);
    void setConsoleInputHandler(const QString &sourceId,
                                DHubConsoleInputHandler handler);
    void clearConsoleInputHandler(const QString &sourceId);
    bool sendConsoleInput(const QByteArray &data);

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
    void textOrCommandReceived(DHubMessageType type, const QString &text, const QByteArray &data);
    void canfdRawFramesReceived(const QList<DHubCanfdFrame> &frames);
    void canfdRowsReceived(const QList<DHubCanfdFrameRow> &rows);
    void canfdRowsSent(const QList<DHubCanfdFrameRow> &rows);
    void channelDataReady(const QList<ChannelData> &data);
    void consoleTextReady(const QString &text);
    void channelActualChanged(const QList<double> &values);
    void pidActualChanged();
    void pidValuesChanged(const QList<double> &values);

private:
    Q_DISABLE_COPY(DataHub)
    class Private;
    Private *pimpl = nullptr;
};

#endif // DATA_HUB_H
