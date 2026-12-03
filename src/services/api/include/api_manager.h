#ifndef API_MANAGER_H
#define API_MANAGER_H

#include <QByteArray>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QStringList>

#include "data_hub_types.h"

#if defined(API_LIBRARY)
#  define API_EXPORT Q_DECL_EXPORT
#else
#  define API_EXPORT Q_DECL_IMPORT
#endif

struct API_EXPORT ApiConfig
{
    QString listenAddress = QStringLiteral("127.0.0.1");
    quint16 port = 8787;
    int maxBatches = 4096;
    int maxTransportEvents = 512;
    bool allowChannelWrite = true;
    bool allowTransportControl = true;
};

struct API_EXPORT ApiTransportEvent
{
    QString type;
    QString message;
    QByteArray data;
    QStringList ports;
    QList<DHubCanfdFrame> frames;
    QList<DHubCanfdFrameRow> rows;
};

// 应用级数据 API：拥有一个 Worker 线程；查询与图表并行消费 DataHub，
// 回环监听时提供受限的通道批次写入。
class API_EXPORT ApiManager : public QObject
{
    Q_OBJECT
public:
    explicit ApiManager(const ApiConfig &config = ApiConfig(),
                        QObject *parent = nullptr);
    ~ApiManager() override;

    void start();
    void stop();
    bool isRunning() const;
    quint16 listenPort() const;

public slots:
    void appendChannelData(const QList<ChannelData> &data);
    void setTransportState(const QString &transport, bool online,
                           const QString &message);
    void setSerialPorts(const QStringList &ports);
    void appendTransportEvent(ApiTransportEvent event);

signals:
    void serverStarted(bool success, const QString &message, quint16 port);
    void dataDropped(quint64 total);
    void channelBatchReceived(int firstChannel, const QList<double> &values);
    void channelSamplesReceived(const QString &sourceId, int firstChannel,
                                int channelCount,
                                const QList<double> &times,
                                const QList<double> &values);
    void serialOpenRequested(const DHubSerialConfig &config);
    void serialCloseRequested();
    void serialSendRequested(const QByteArray &data);
    void serialProtocolRequested(int protocol);
    void serialPeriodSendRequested(const QByteArray &data, int intervalMs);
    void serialStopPeriodSendRequested();
    void canfdOpenRequested(const DHubCanfdConfig &config);
    void canfdCloseRequested();
    void canfdSendRequested(const DHubCanfdFrame &frame, int count,
                            int intervalMs, bool idIncrease);
    void canfdStopSendRequested();
    void ethernetOpenRequested(const DHubEthernetConfig &config);
    void ethernetCloseRequested();
    void ltmStartRequested();
    void ltmStopRequested();
    void ltmResetRequested();
    void ltmTextRequested(const QByteArray &data);
    void ltmTargetRequested(const QByteArray &data);
    void ltmPidParametersRequested(const QByteArray &data);
    void ltmPidPeriodRequested(const QByteArray &data);

private:
    Q_DISABLE_COPY(ApiManager)
    class Private;
    Private *pimpl = nullptr;
};

Q_DECLARE_METATYPE(ApiConfig)
Q_DECLARE_METATYPE(ApiTransportEvent)

#endif // API_MANAGER_H
