#ifndef I_DATA_HUB_SERVICE_H
#define I_DATA_HUB_SERVICE_H

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include "chart_manager.h"

#if defined(DATA_HUB_LIBRARY)
#  define DATA_HUB_EXPORT Q_DECL_EXPORT
#else
#  define DATA_HUB_EXPORT Q_DECL_IMPORT
#endif

#define MAX_CHANNEL_SIZE 32
#define PID_CHANNEL_SIZE 5

// UI 层只依赖这些普通参数，不直接接触具体设备模块的配置结构。
struct DataHubCanfdConfig
{
    int vendor = 0;
    int deviceType = 0;
    int channels = 1;
    quint32 abitBaud = 500000;
    quint32 dbitBaud = 2000000;
    int canfdStandard = 0;
};

struct DataHubEthernetConfig
{
    QString host;
    quint16 port = 0;
    QString localAddress;
};

enum DataHubMessageType
{
    DataHubMessage_Text = 0,
    DataHubMessage_Start,
    DataHubMessage_Stop
};

// DataHub 对应用层的只读数据与控制契约。
class DATA_HUB_EXPORT IDataHubService : public QObject
{
    Q_OBJECT
public:
    explicit IDataHubService(QObject *parent = nullptr) : QObject(parent) {}
    ~IDataHubService() override = default;

public slots:
    virtual void openSerial(int port, int check, int stopBits, int dataBits, quint32 baud) = 0;
    virtual void closeSerial() = 0;
    virtual void openCanfd(const DataHubCanfdConfig &config) = 0;
    virtual void closeCanfd() = 0;
    virtual void openEthernet(const DataHubEthernetConfig &config) = 0;
    virtual void closeEthernet() = 0;

    virtual void sendStart() = 0;
    virtual void sendStop() = 0;
    virtual void sendReset() = 0;
    virtual void sendText(const QByteArray &data) = 0;
    virtual void sendTarget(const QByteArray &data) = 0;
    virtual void sendPidParameters(const QByteArray &data) = 0;
    virtual void sendPidPeriod(const QByteArray &data) = 0;
    virtual void startPeriodSendText(const QByteArray &data, int intervalMs) = 0;
    virtual void stopPeriodSend() = 0;
    virtual void setSerialProtocol(int protocol) = 0;
    virtual void setUpgradeMode(bool active) = 0;

signals:
    void serialOpened(bool success, const QString &message);
    void serialClosed();
    void serialPortsChanged(const QStringList &ports);
    void canfdOpened(bool success, const QString &message);
    void canfdClosed();
    void canfdError(const QString &message);
    void canfdOnlineChanged(bool online);
    void canfdBusError(quint32 errorCode, int channel);
    void canfdDropped(int dropped, quint64 total);
    void ethernetOpened(bool success, const QString &message);
    void ethernetClosed();
    void ethernetError(const QString &message);

    void textOrCommandReceived(DataHubMessageType type, const QString &text,
                               const QByteArray &data);
    void channelDataReady(const QList<ChannelData> &data);
    void channelActualChanged(const QList<double> &values);
    void pidActualChanged();
    void pidValuesChanged(const QList<double> &values);
};

Q_DECLARE_METATYPE(ChannelData)
Q_DECLARE_METATYPE(QList<ChannelData>)
Q_DECLARE_METATYPE(DataHubCanfdConfig)
Q_DECLARE_METATYPE(DataHubEthernetConfig)
Q_DECLARE_METATYPE(DataHubMessageType)

#endif // I_DATA_HUB_SERVICE_H
