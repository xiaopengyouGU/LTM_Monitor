#include "api_worker.h"
#include "api_worker_private.h"

#include <QHostAddress>
#include <QHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponse>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSet>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>
#include <utility>

// 数据查询、Worker 生命周期与路由注册。
namespace {

QJsonValue finiteNumber(double value)
{
    return std::isfinite(value) ? QJsonValue(value) : QJsonValue(QJsonValue::Null);
}

} // namespace

bool ApiWorker::Private::parsePositiveUInt(
    const QUrlQuery &query, const QString &key, quint64 *value,
    bool *present, QString *error) const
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
    httpServer->route(
        QStringLiteral("/api/v1/channels/batch"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &request) {
            return writeChannelBatch(request);
        });
    httpServer->route(
        QStringLiteral("/api/v1/channels/samples"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &request) {
            return writeChannelSamples(request);
        });
    registerControlRoutes(httpServer);
}

QHttpServerResponse ApiWorker::Private::health() const
{
    QJsonObject response;
    response["schema"] = QStringLiteral("ltm.api.v1");
    response["status"] = QStringLiteral("ok");
    response["port"] = int(listenPort);
    response["latest_cursor"] = qint64(latestSequence);
    response["buffered_batches"] = int(batches.size());
    response["dropped_batches"]  = qint64(droppedBatches);
    response["transport_control_enabled"] = controlAllowed();
    response["latest_transport_event"] = qint64(latestEventSequence);
    response["buffered_transport_events"] = int(events.size());
    response["max_transport_events"] = config.maxTransportEvents;
    return json(response);
}

QHttpServerResponse ApiWorker::Private::latest(const QHttpServerRequest &request) const
{
    QSet<int> filter;
    QString error;
    if (!parseChannels(request.query(), &filter, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);

    QJsonObject response;
    response["schema"] = QStringLiteral("ltm.channels.v1");
    response["latest_cursor"] = qint64(latestSequence);
    response["next_cursor"]   = qint64(latestSequence);
    response["data_gap"] = false;
    response["has_more"] = false;

    QJsonArray result;
    if (!batches.empty())
        result.append(batchJson(batches.back(), filter));
    response["batches"] = result;
    return json(response);
}

QHttpServerResponse ApiWorker::Private::data(const QHttpServerRequest &request) const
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

    const quint64 firstSequence = batches.empty()
                                      ? latestSequence + 1
                                      : batches.front().sequence;
    const bool gap = hasAfter && afterSequence < latestSequence
                     && !batches.empty()
                     && firstSequence > afterSequence + 1;

    QJsonArray array;
    quint64 nextCursor = hasAfter ? afterSequence : 0;
    int scanned = 0;
    auto it = batches.begin();
    if (hasAfter) {
        // 序号单调递增，直接用二分跳过游标之前的历史批次。
        it = std::upper_bound(
            batches.begin(), batches.end(), afterSequence,
            [](quint64 sequence, const Batch &batch) {
                return sequence < batch.sequence;
            });
    }
    for (; it != batches.end(); ++it) {
        if (scanned >= limit)
            break;
        const Batch &batch = *it;
        array.append(batchJson(batch, filter));
        nextCursor = batch.sequence;
        ++scanned;
    }
    if (!hasAfter && batches.empty())
        nextCursor = latestSequence;

    QJsonObject response;
    response["schema"] = QStringLiteral("ltm.channels.v1");
    response["first_cursor"]  = qint64(firstSequence);
    response["latest_cursor"] = qint64(latestSequence);
    response["next_cursor"]   = qint64(nextCursor);
    response["has_more"] = latestSequence > nextCursor;
    response["data_gap"] = gap;
    response["batches"]  = array;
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
        channel["time"]  = finiteNumber(it.value().time);
        channel["value"] = finiteNumber(it.value().value);
        channel["batch_seq"] = qint64(it.value().sequence);
        array.append(channel);
    }
    response["channels"] = array;
    return json(response);
}

QHttpServerResponse ApiWorker::Private::writeChannelBatch(
    const QHttpServerRequest &request)
{
    if (!channelWriteAllowed()) {
        return json({{"error", QStringLiteral("通道写入未启用")}},
                    QHttpServerResponse::StatusCode::Forbidden);
    }

    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(request.body(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        return json({{"error", QStringLiteral("请求体必须是 JSON 对象")}},
                    QHttpServerResponse::StatusCode::BadRequest);
    }

    const QJsonObject object = document.object();
    const QJsonValue firstValue  = object.value(QStringLiteral("first_channel"));
    const QJsonValue valuesValue = object.value(QStringLiteral("values"));
    if (!firstValue.isDouble() || !valuesValue.isArray()
        || std::floor(firstValue.toDouble()) != firstValue.toDouble()) {
        return json(
            {{"error", QStringLiteral("需要 first_channel 和 values 数组")}},
            QHttpServerResponse::StatusCode::BadRequest);
    }

    const int firstChannel = firstValue.toInt(-1);
    const QJsonArray array = valuesValue.toArray();
    if (firstChannel < 0 || array.isEmpty()
        || firstChannel + array.size() > MAX_CHANNEL_SIZE) {
        return json(
            {{"error", QStringLiteral("通道范围超过 0..%1")
                           .arg(MAX_CHANNEL_SIZE - 1)}},
            QHttpServerResponse::StatusCode::BadRequest);
    }

    QList<double> values;
    values.reserve(array.size());
    for (const QJsonValue &value : array) {
        if (value.isNull())
            values.append(qQNaN());
        else if (value.isDouble())
            values.append(value.toDouble());
        else {
            return json(
                {{"error", QStringLiteral("values 只能包含数字或 null")}},
                QHttpServerResponse::StatusCode::BadRequest);
        }
    }

    emit owner->channelBatchReceived(firstChannel, values);
    return json({{"accepted", true},
                 {"first_channel", firstChannel},
                 {"count", values.size()}},
                QHttpServerResponse::StatusCode::Accepted);
}

bool ApiWorker::Private::channelWriteAllowed() const
{
    QHostAddress address;
    const bool loopbackAddress =
        config.listenAddress == QStringLiteral("localhost")
        || (address.setAddress(config.listenAddress)
            && address.isLoopback());
    return config.allowChannelWrite && loopbackAddress;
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

void ApiWorker::Private::pushEvent(ApiTransportEvent event)
{
    if (!server || event.type.isEmpty())
        return;

    EventRecord record;
    record.sequence = ++latestEventSequence;
    record.event = std::move(event);
    events.push_back(std::move(record));
    while (int(events.size()) > config.maxTransportEvents)
        events.pop_front();
}

QHttpServerResponse ApiWorker::Private::json(const QJsonObject &object, QHttpServerResponse::StatusCode status) const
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

    pimpl->config = config;
    pimpl->config.maxBatches = qMax(1, config.maxBatches);
    pimpl->config.maxTransportEvents =
        qBound(16, config.maxTransportEvents, 32768);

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
    batch.channels = data;
    pimpl->batches.push_back(batch);

    for (const ChannelData &channel : data) {
        if (channel.times.isEmpty() || channel.values.isEmpty())
            continue;
        Private::ChannelState state;
        state.time = channel.times.last();
        state.value = channel.values.last();
        state.sequence = batch.sequence;
        pimpl->latestChannels.insert(channel.channel, state);
    }

    while (int(pimpl->batches.size()) > pimpl->config.maxBatches) {
        pimpl->batches.pop_front();
        ++pimpl->droppedBatches;
    }
    if (pimpl->droppedBatches == 1
        || (pimpl->droppedBatches > 0 && pimpl->droppedBatches % 100 == 0))
        emit dataDropped(pimpl->droppedBatches);
}

void ApiWorker::updateTransportState(
    const QString &transport, bool online, const QString &message)
{
    if (!pimpl->server || transport.isEmpty())
        return;

    Private::TransportState state;
    state.online = online;
    state.message = message;
    pimpl->transportStates.insert(transport, state);

    ApiTransportEvent event;
    event.type = QStringLiteral("transport.") + transport;
    event.message =
        message.isEmpty() ? (online ? QStringLiteral("online")
                                    : QStringLiteral("offline"))
                          : message;
    pimpl->pushEvent(std::move(event));
}

void ApiWorker::updateSerialPorts(const QStringList &ports)
{
    if (!pimpl->server)
        return;
    pimpl->ports = ports;

    ApiTransportEvent event;
    event.type = QStringLiteral("serial.ports");
    event.ports = ports;
    pimpl->pushEvent(std::move(event));
}

void ApiWorker::appendTransportEvent(ApiTransportEvent event)
{
    pimpl->pushEvent(std::move(event));
}

QHttpServerResponse ApiWorker::Private::writeChannelSamples(
    const QHttpServerRequest &request)
{
    if (!channelWriteAllowed()) {
        return json({{"error", QStringLiteral("通道写入未启用")}},
                    QHttpServerResponse::StatusCode::Forbidden);
    }

    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(request.body(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        return json({{"error", QStringLiteral("请求体必须是 JSON 对象")}},
                    QHttpServerResponse::StatusCode::BadRequest);
    }

    const QJsonObject object = document.object();
    const QJsonValue firstValue =
        object.value(QStringLiteral("first_channel"));
    const QJsonValue countValue =
        object.value(QStringLiteral("channel_count"));
    const QJsonValue timesValue = object.value(QStringLiteral("times"));
    const QJsonValue valuesValue = object.value(QStringLiteral("values"));
    const int firstChannel = firstValue.toInt(-1);
    const int channelCount = countValue.toInt(1);
    if (!firstValue.isDouble() || std::floor(firstValue.toDouble())
            != firstValue.toDouble()
        || !countValue.isDouble() || !timesValue.isArray()
        || !valuesValue.isArray()) {
        return json(
            {{"error", QStringLiteral(
                           "需要 first_channel、channel_count、times 和 values")}},
            QHttpServerResponse::StatusCode::BadRequest);
    }
    if (firstChannel < 0 || channelCount <= 0
        || firstChannel + channelCount > MAX_CHANNEL_SIZE) {
        return json(
            {{"error", QStringLiteral("通道范围超过 0..%1")
                           .arg(MAX_CHANNEL_SIZE - 1)}},
            QHttpServerResponse::StatusCode::BadRequest);
    }

    const QJsonArray timeArray = timesValue.toArray();
    const QJsonArray valueArray = valuesValue.toArray();
    if (timeArray.isEmpty() || timeArray.size() > 10000
        || valueArray.size() != timeArray.size() * channelCount) {
        return json(
            {{"error", QStringLiteral(
                           "times 必须为 1..10000 项，且 values 长度等于 times×channel_count")}},
            QHttpServerResponse::StatusCode::BadRequest);
    }

    QList<double> times;
    QList<double> values;
    times.reserve(timeArray.size());
    values.reserve(valueArray.size());
    for (const QJsonValue &value : timeArray) {
        if (!value.isDouble()) {
            return json({{"error", QStringLiteral("times 只能包含数字")}},
                        QHttpServerResponse::StatusCode::BadRequest);
        }
        times.append(value.toDouble());
    }
    for (const QJsonValue &value : valueArray) {
        if (value.isNull())
            values.append(qQNaN());
        else if (value.isDouble())
            values.append(value.toDouble());
        else {
            return json({{"error", QStringLiteral("values 只能包含数字或 null")}},
                        QHttpServerResponse::StatusCode::BadRequest);
        }
    }

    QString sourceId =
        object.value(QStringLiteral("source_id")).toString().trimmed();
    if (sourceId.isEmpty())
        sourceId = QStringLiteral("api.inject");
    emit owner->channelSamplesReceived(
        sourceId, firstChannel, channelCount, times, values);
    return json({{"accepted", true},
                 {"first_channel", firstChannel},
                 {"channel_count", channelCount},
                 {"sample_count", times.size()}},
                QHttpServerResponse::StatusCode::Accepted);
}
