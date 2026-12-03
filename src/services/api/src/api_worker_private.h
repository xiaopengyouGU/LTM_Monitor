#ifndef API_WORKER_PRIVATE_H
#define API_WORKER_PRIVATE_H

#include "api_worker.h"

#include <QHttpServerRequest>
#include <QHttpServerResponse>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QUrlQuery>

#include <deque>

class QHttpServer;

// ApiWorker 的线程内状态；实现按数据查询/控制和生命周期拆分。
class ApiWorker::Private
{
public:
    struct ChannelState
    {
        double time = 0.0;
        double value = 0.0;
        quint64 sequence = 0;
    };

    struct Batch
    {
        quint64 sequence = 0;
        QList<ChannelData> channels;
    };

    struct TransportState
    {
        bool online = false;
        QString message;
    };

    struct EventRecord
    {
        quint64 sequence = 0;
        ApiTransportEvent event;
    };

    explicit Private(ApiWorker *owner) : owner(owner) {}

    void setupRoutes(QHttpServer *server);
    void registerControlRoutes(QHttpServer *server);
    QHttpServerResponse health() const;
    QHttpServerResponse latest(const QHttpServerRequest &request) const;
    QHttpServerResponse data(const QHttpServerRequest &request) const;
    QHttpServerResponse channels() const;
    QHttpServerResponse writeChannelBatch(const QHttpServerRequest &request);
    QHttpServerResponse writeChannelSamples(const QHttpServerRequest &request);

    QHttpServerResponse transports() const;
    QHttpServerResponse serialPorts() const;
    QHttpServerResponse transportEvents(const QHttpServerRequest &request) const;
    QHttpServerResponse openSerial(const QHttpServerRequest &request);
    QHttpServerResponse sendSerial(const QHttpServerRequest &request);
    QHttpServerResponse setSerialProtocol(const QHttpServerRequest &request);
    QHttpServerResponse startSerialPeriodSend(const QHttpServerRequest &request);
    QHttpServerResponse openCanfd(const QHttpServerRequest &request);
    QHttpServerResponse sendCanfd(const QHttpServerRequest &request);
    QHttpServerResponse openEthernet(const QHttpServerRequest &request);
    QHttpServerResponse sendLtmText(const QHttpServerRequest &request,
                                    const QString &kind);

    bool parsePositiveUInt(const QUrlQuery &query, const QString &key,
                           quint64 *value, bool *present, QString *error) const;
    bool parseChannels(const QUrlQuery &query, QSet<int> *result,
                       QString *error) const;
    bool channelWriteAllowed() const;
    bool controlAllowed() const;
    bool readJsonObject(const QHttpServerRequest &request,
                        QJsonObject *object, QString *error) const;
    bool readPayload(const QJsonObject &object, QByteArray *data,
                     QString *error) const;
    QJsonObject batchJson(const Batch &batch, const QSet<int> &filter) const;
    QJsonObject eventJson(const EventRecord &record, bool useBase64) const;
    void pushEvent(ApiTransportEvent event);
    QHttpServerResponse accepted(const QString &operation) const;
    QHttpServerResponse json(const QJsonObject &object,
                             QHttpServerResponse::StatusCode status
                                 = QHttpServerResponse::StatusCode::Ok) const;

    ApiWorker *owner = nullptr;
    QHttpServer *server = nullptr;
    ApiConfig config;
    std::deque<Batch> batches;
    QMap<int, ChannelState> latestChannels;
    QMap<QString, TransportState> transportStates;
    QStringList ports;
    std::deque<EventRecord> events;
    quint64 latestEventSequence = 0;
    quint64 latestSequence = 0;
    quint64 droppedBatches = 0;
    quint16 listenPort = 0;
};

#endif // API_WORKER_PRIVATE_H
