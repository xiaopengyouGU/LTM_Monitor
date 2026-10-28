#include "api_worker.h"

#include <QDateTime>
#include <QHostAddress>
#include <QHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponse>
#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QUrlQuery>

#include <cmath>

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
        qint64 receivedMs = 0;
        QList<ChannelData> channels;
    };

    explicit Private(ApiWorker *owner) : owner(owner) {}

    void setupRoutes(QHttpServer *server);
    QHttpServerResponse health() const;
    QHttpServerResponse latest(const QHttpServerRequest &request) const;
    QHttpServerResponse data(const QHttpServerRequest &request) const;
    QHttpServerResponse channels() const;

    bool parseChannels(const QUrlQuery &query, QSet<int> *result,
                       QString *error) const;
    QJsonObject batchJson(const Batch &batch, const QSet<int> &filter) const;
    QHttpServerResponse json(const QJsonObject &object,
                             QHttpServerResponse::StatusCode status
                                 = QHttpServerResponse::StatusCode::Ok) const;

    ApiWorker *owner = nullptr;
    QHttpServer *server = nullptr;
    ApiConfig config;
    QList<Batch> batches;
    QMap<int, ChannelState> latestChannels;
    quint64 latestSequence = 0;
    quint64 droppedBatches = 0;
    quint16 listenPort = 0;
};

namespace {

QJsonValue finiteNumber(double value)
{
    return std::isfinite(value) ? QJsonValue(value) : QJsonValue(QJsonValue::Null);
}

bool parsePositiveUInt(const QUrlQuery &query, const QString &key,
                       quint64 *value, bool *present, QString *error)
{
    *present = query.hasQueryItem(key);
    if (!*present)
        return true;
    bool ok = false;
    const quint64 parsed = query.queryItemValue(key).toULongLong(&ok);
    if (!ok) {
        *error = QStringLiteral("查询参数 %1 必须是非负整数").arg(key);
        return false;
    }
    *value = parsed;
    return true;
}

} // namespace

void ApiWorker::Private::setupRoutes(QHttpServer *httpServer)
{
    httpServer->route(
        QStringLiteral("/api/v1/health"), QHttpServerRequest::Method::Get,
        [this]() { return health(); });
    httpServer->route(
        QStringLiteral("/api/v1/data/latest"), QHttpServerRequest::Method::Get,
        [this](const QHttpServerRequest &request) { return latest(request); });
    httpServer->route(
        QStringLiteral("/api/v1/data"), QHttpServerRequest::Method::Get,
        [this](const QHttpServerRequest &request) { return data(request); });
    httpServer->route(
        QStringLiteral("/api/v1/channels"), QHttpServerRequest::Method::Get,
        [this]() { return channels(); });
}

QHttpServerResponse ApiWorker::Private::health() const
{
    QJsonObject response;
    response["schema"] = QStringLiteral("ltm.api.v1");
    response["status"] = QStringLiteral("ok");
    response["port"] = int(listenPort);
    response["latest_cursor"] = qint64(latestSequence);
    response["buffered_batches"] = batches.size();
    response["dropped_batches"] = qint64(droppedBatches);
    return json(response);
}

QHttpServerResponse ApiWorker::Private::latest(
    const QHttpServerRequest &request) const
{
    QSet<int> filter;
    QString error;
    if (!parseChannels(request.query(), &filter, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);

    QJsonObject response;
    response["schema"] = QStringLiteral("ltm.channels.v1");
    response["latest_cursor"] = qint64(latestSequence);
    response["next_cursor"] = qint64(latestSequence);
    response["data_gap"] = false;
    response["has_more"] = false;

    QJsonArray result;
    if (!batches.isEmpty())
        result.append(batchJson(batches.last(), filter));
    response["batches"] = result;
    return json(response);
}

QHttpServerResponse ApiWorker::Private::data(
    const QHttpServerRequest &request) const
{
    const QUrlQuery query = request.query();
    QString error;
    quint64 afterSequence = 0;
    bool hasAfter = false;
    if (!parsePositiveUInt(query, QStringLiteral("after_seq"),
                           &afterSequence, &hasAfter, &error)) {
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);
    }

    int limit = 100;
    if (query.hasQueryItem(QStringLiteral("limit"))) {
        bool ok = false;
        limit = query.queryItemValue(QStringLiteral("limit")).toInt(&ok);
        if (!ok || limit <= 0 || limit > 1000) {
            return json({{"error", QStringLiteral("limit 必须在 1..1000 之间")}},
                        QHttpServerResponse::StatusCode::BadRequest);
        }
    }

    QSet<int> filter;
    if (!parseChannels(query, &filter, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);

    const quint64 firstSequence = batches.isEmpty()
                                      ? latestSequence + 1
                                      : batches.first().sequence;
    const bool gap = hasAfter && afterSequence < latestSequence
                     && !batches.isEmpty()
                     && firstSequence > afterSequence + 1;

    QJsonArray array;
    quint64 nextCursor = hasAfter ? afterSequence : 0;
    int scanned = 0;
    for (const Batch &batch : batches) {
        if (hasAfter && batch.sequence <= afterSequence)
            continue;
        if (scanned >= limit)
            break;
        array.append(batchJson(batch, filter));
        nextCursor = batch.sequence;
        ++scanned;
    }
    if (!hasAfter && batches.isEmpty())
        nextCursor = latestSequence;

    QJsonObject response;
    response["schema"] = QStringLiteral("ltm.channels.v1");
    response["first_cursor"] = qint64(firstSequence);
    response["latest_cursor"] = qint64(latestSequence);
    response["next_cursor"] = qint64(nextCursor);
    response["has_more"] = latestSequence > nextCursor;
    response["data_gap"] = gap;
    response["batches"] = array;
    return json(response);
}

QHttpServerResponse ApiWorker::Private::channels() const
{
    QJsonObject response;
    response["schema"] = QStringLiteral("ltm.channels.v1");
    response["latest_cursor"] = qint64(latestSequence);

    QJsonArray array;
    for (auto it = latestChannels.constBegin();
         it != latestChannels.constEnd(); ++it) {
        QJsonObject channel;
        channel["channel"] = it.key();
        channel["time"] = finiteNumber(it.value().time);
        channel["value"] = finiteNumber(it.value().value);
        channel["batch_seq"] = qint64(it.value().sequence);
        array.append(channel);
    }
    response["channels"] = array;
    return json(response);
}

bool ApiWorker::Private::parseChannels(const QUrlQuery &query, QSet<int> *result,
                                       QString *error) const
{
    if (!query.hasQueryItem(QStringLiteral("channels")))
        return true;

    const QString text = query.queryItemValue(QStringLiteral("channels")).trimmed();
    if (text.isEmpty())
        return true;

    const QStringList items = text.split(',', Qt::SkipEmptyParts);
    for (const QString &item : items) {
        bool ok = false;
        const int channel = item.trimmed().toInt(&ok);
        if (!ok || channel < 0) {
            *error = QStringLiteral("channels 必须是逗号分隔的非负通道号");
            result->clear();
            return false;
        }
        result->insert(channel);
    }
    return true;
}

QJsonObject ApiWorker::Private::batchJson(const Batch &batch,
                                          const QSet<int> &filter) const
{
    QJsonObject object;
    object["sequence"] = qint64(batch.sequence);
    object["received_ms"] = qint64(batch.receivedMs);

    QJsonArray channelsArray;
    for (const ChannelData &data : batch.channels) {
        if (!filter.isEmpty() && !filter.contains(data.channel))
            continue;

        QJsonObject channel;
        channel["channel"] = data.channel;
        QJsonArray times;
        QJsonArray values;
        const int count = qMin(data.times.size(), data.values.size());
        for (int i = 0; i < count; ++i) {
            times.append(finiteNumber(data.times.at(i)));
            values.append(finiteNumber(data.values.at(i)));
        }
        channel["times"] = times;
        channel["values"] = values;
        channelsArray.append(channel);
    }
    object["channels"] = channelsArray;
    return object;
}

QHttpServerResponse ApiWorker::Private::json(
    const QJsonObject &object, QHttpServerResponse::StatusCode status) const
{
    QHttpServerResponse response(object, status);
    response.setHeader("Cache-Control", "no-store");
    return response;
}

ApiWorker::ApiWorker(QObject *parent)
    : QObject(parent), pimpl(new Private(this))
{
}

ApiWorker::~ApiWorker()
{
    stop();
    delete pimpl;
}

void ApiWorker::start(const ApiConfig &config)
{
    if (pimpl->server)
        return;

    auto *server = new QHttpServer(this);
    pimpl->setupRoutes(server);
    QHostAddress address;
    if (config.listenAddress == QStringLiteral("localhost"))
        address = QHostAddress::LocalHost;
    else if (!address.setAddress(config.listenAddress)) {
        delete server;
        emit serverStarted(false, QStringLiteral("无效的监听地址"), 0);
        return;
    }

    const quint16 port = server->listen(address, config.port);
    if (port == 0) {
        delete server;
        emit serverStarted(false, QStringLiteral("HTTP 端口绑定失败"), 0);
        return;
    }

    pimpl->config = config;
    pimpl->config.maxBatches = qMax(1, config.maxBatches);
    pimpl->server = server;
    pimpl->listenPort = port;
    emit serverStarted(true, QStringLiteral("API 服务已启动"), port);
}

void ApiWorker::stop()
{
    if (!pimpl->server)
        return;
    delete pimpl->server;
    pimpl->server = nullptr;
    pimpl->listenPort = 0;
}

void ApiWorker::appendChannelData(const QList<ChannelData> &data)
{
    if (!pimpl->server || data.isEmpty())
        return;

    Private::Batch batch;
    batch.sequence = ++pimpl->latestSequence;
    batch.receivedMs = QDateTime::currentMSecsSinceEpoch();
    batch.channels = data;
    pimpl->batches.append(batch);

    for (const ChannelData &channel : data) {
        if (channel.times.isEmpty() || channel.values.isEmpty())
            continue;
        Private::ChannelState state;
        state.time = channel.times.last();
        state.value = channel.values.last();
        state.sequence = batch.sequence;
        pimpl->latestChannels.insert(channel.channel, state);
    }

    while (pimpl->batches.size() > pimpl->config.maxBatches) {
        pimpl->batches.removeFirst();
        ++pimpl->droppedBatches;
    }
    if (pimpl->droppedBatches == 1
        || (pimpl->droppedBatches > 0 && pimpl->droppedBatches % 100 == 0))
        emit dataDropped(pimpl->droppedBatches);
}
