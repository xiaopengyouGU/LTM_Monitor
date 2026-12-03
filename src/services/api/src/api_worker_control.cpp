#include "api_worker_private.h"

#include <QHostAddress>
#include <QHttpServer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>

#include <algorithm>

// HTTP 参数校验、传输控制分发与事件序列化。

QHttpServerResponse ApiWorker::Private::transports() const
{
    QJsonObject response;
    response["schema"] = QStringLiteral("ltm.transport.v1");
    response["latest_event_cursor"] = qint64(latestEventSequence);
    response["control_enabled"] = controlAllowed();

    for (const QString &name :
         {QStringLiteral("serial"), QStringLiteral("canfd"),
          QStringLiteral("ethernet")}) {
        const TransportState state =
            transportStates.value(name, TransportState{});
        QJsonObject item;
        item["online"] = state.online;
        item["message"] = state.message;
        if (name == QStringLiteral("serial"))
            item["ports"] = QJsonArray::fromStringList(ports);
        response[name] = item;
    }
    return json(response);
}

QHttpServerResponse ApiWorker::Private::serialPorts() const
{
    return json({{"schema", QStringLiteral("ltm.serial_ports.v1")},
                 {"ports", QJsonArray::fromStringList(ports)}});
}

QHttpServerResponse ApiWorker::Private::transportEvents(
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
        if (!ok || limit <= 0 || limit > 500) {
            return json({{"error", QStringLiteral("limit 必须在 1..500 之间")}},
                        QHttpServerResponse::StatusCode::BadRequest);
        }
    }
    const QString dataFormat =
        query.queryItemValue(QStringLiteral("data_format"))
            .trimmed().toLower();
    if (!dataFormat.isEmpty() && dataFormat != QStringLiteral("hex")
        && dataFormat != QStringLiteral("base64")) {
        return json({{"error", QStringLiteral("data_format 只能为 hex 或 base64")}},
                    QHttpServerResponse::StatusCode::BadRequest);
    }
    const bool useBase64 = dataFormat == QStringLiteral("base64");
    const quint64 firstSequence =
        events.empty() ? latestEventSequence + 1 : events.front().sequence;
    const bool dataGap = hasAfter && afterSequence < latestEventSequence
                         && !events.empty()
                         && firstSequence > afterSequence + 1;

    QJsonArray result;
    quint64 nextCursor = hasAfter ? afterSequence : 0;
    int scanned = 0;
    auto it = events.begin();
    if (hasAfter) {
        it = std::upper_bound(
            events.begin(), events.end(), afterSequence,
            [](quint64 sequence, const EventRecord &record) {
                return sequence < record.sequence;
            });
    }
    for (; it != events.end() && scanned < limit; ++it, ++scanned) {
        result.append(eventJson(*it, useBase64));
        nextCursor = it->sequence;
    }

    return json({{"schema", QStringLiteral("ltm.transport_events.v1")},
                 {"first_cursor", qint64(firstSequence)},
                 {"latest_cursor", qint64(latestEventSequence)},
                 {"next_cursor", qint64(nextCursor)},
                 {"has_more", latestEventSequence > nextCursor},
                 {"data_gap", dataGap},
                 {"data_format", useBase64 ? QStringLiteral("base64")
                                           : QStringLiteral("hex")},
                 {"events", result}});
}

QHttpServerResponse ApiWorker::Private::openSerial(
    const QHttpServerRequest &request)
{
    if (!controlAllowed())
        return json({{"error", QStringLiteral("传输控制未启用")}},
                    QHttpServerResponse::StatusCode::Forbidden);

    QJsonObject object;
    QString error;
    if (!readJsonObject(request, &object, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);

    DHubSerialConfig config;
    config.port = object.value(QStringLiteral("port")).toInt(-1);
    config.baud = quint32(object.value(QStringLiteral("baud")).toDouble(115200));
    config.check = object.value(QStringLiteral("check")).toInt(0);
    config.stopBits = object.value(QStringLiteral("stop_bits")).toInt(1);
    config.dataBits = object.value(QStringLiteral("data_bits")).toInt(8);
    if (config.port < 0 || config.port > 255 || config.baud == 0
        || config.check < 0 || config.check > 4
        || (config.stopBits != 1 && config.stopBits != 2)
        || config.dataBits < 5 || config.dataBits > 8) {
        return json({{"error", QStringLiteral("串口配置无效")}},
                    QHttpServerResponse::StatusCode::BadRequest);
    }

    transportStates[QStringLiteral("serial")] =
        TransportState{false, QStringLiteral("正在打开")};
    emit owner->serialOpenRequested(config);
    return accepted(QStringLiteral("serial.open"));
}

QHttpServerResponse ApiWorker::Private::sendSerial(
    const QHttpServerRequest &request)
{
    if (!controlAllowed())
        return json({{"error", QStringLiteral("传输控制未启用")}},
                    QHttpServerResponse::StatusCode::Forbidden);
    QJsonObject object;
    QString error;
    if (!readJsonObject(request, &object, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);
    QByteArray data;
    if (!readPayload(object, &data, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);
    emit owner->serialSendRequested(data);
    return accepted(QStringLiteral("serial.send"));
}

QHttpServerResponse ApiWorker::Private::setSerialProtocol(
    const QHttpServerRequest &request)
{
    if (!controlAllowed())
        return json({{"error", QStringLiteral("传输控制未启用")}},
                    QHttpServerResponse::StatusCode::Forbidden);
    QJsonObject object;
    QString error;
    if (!readJsonObject(request, &object, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);
    const int protocol = object.value(QStringLiteral("protocol")).toInt(-1);
    if (protocol < 0 || protocol > 2) {
        return json({{"error", QStringLiteral("protocol 只能为 0(LTM)、1(Common) 或 2(VOFA+)")}},
                    QHttpServerResponse::StatusCode::BadRequest);
    }
    emit owner->serialProtocolRequested(protocol);
    return accepted(QStringLiteral("serial.protocol"));
}

QHttpServerResponse ApiWorker::Private::startSerialPeriodSend(
    const QHttpServerRequest &request)
{
    if (!controlAllowed())
        return json({{"error", QStringLiteral("传输控制未启用")}},
                    QHttpServerResponse::StatusCode::Forbidden);
    QJsonObject object;
    QString error;
    if (!readJsonObject(request, &object, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);
    QByteArray data;
    if (!readPayload(object, &data, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);
    const int intervalMs = object.value(QStringLiteral("interval_ms")).toInt(0);
    if (intervalMs <= 0) {
        return json({{"error", QStringLiteral("interval_ms 必须大于 0")}},
                    QHttpServerResponse::StatusCode::BadRequest);
    }
    emit owner->serialPeriodSendRequested(data, intervalMs);
    return accepted(QStringLiteral("serial.period_send"));
}

QHttpServerResponse ApiWorker::Private::openCanfd(
    const QHttpServerRequest &request)
{
    if (!controlAllowed())
        return json({{"error", QStringLiteral("传输控制未启用")}},
                    QHttpServerResponse::StatusCode::Forbidden);
    QJsonObject object;
    QString error;
    if (!readJsonObject(request, &object, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);

    DHubCanfdConfig config;
    config.vendor = object.value(QStringLiteral("vendor")).toInt(-1);
    config.deviceType = object.value(QStringLiteral("device_type")).toInt(0);
    config.channels = object.value(QStringLiteral("channels")).toInt(1);
    config.abitBaud = quint32(object.value(QStringLiteral("abit_baud")).toDouble(500000));
    config.dbitBaud = quint32(object.value(QStringLiteral("dbit_baud")).toDouble(2000000));
    config.canfdStandard =
        object.value(QStringLiteral("standard")).toInt(0);
    if (config.vendor < 0 || config.deviceType < 0
        || config.channels < 1 || config.channels > 8
        || config.abitBaud == 0 || config.dbitBaud == 0
        || config.canfdStandard < 0 || config.canfdStandard > 1) {
        return json({{"error", QStringLiteral("CAN-FD 配置无效")}},
                    QHttpServerResponse::StatusCode::BadRequest);
    }

    transportStates[QStringLiteral("canfd")] =
        TransportState{false, QStringLiteral("正在打开")};
    emit owner->canfdOpenRequested(config);
    return accepted(QStringLiteral("canfd.open"));
}

QHttpServerResponse ApiWorker::Private::sendCanfd(
    const QHttpServerRequest &request)
{
    if (!controlAllowed())
        return json({{"error", QStringLiteral("传输控制未启用")}},
                    QHttpServerResponse::StatusCode::Forbidden);
    QJsonObject object;
    QString error;
    if (!readJsonObject(request, &object, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);

    const QJsonValue idValue = object.value(QStringLiteral("id"));
    bool idOk = false;
    quint32 id = 0;
    if (idValue.isDouble()) {
        id = quint32(idValue.toDouble());
        idOk = idValue.toDouble() >= 0;
    } else if (idValue.isString()) {
        id = idValue.toString().toUInt(&idOk, 0);
    }
    if (!idOk) {
        return json({{"error", QStringLiteral("id 必须是整数或十六进制字符串")}},
                    QHttpServerResponse::StatusCode::BadRequest);
    }

    DHubCanfdFrame frame;
    frame.id = id;
    frame.channel = quint8(object.value(QStringLiteral("channel")).toInt(0));
    frame.isFd = object.value(QStringLiteral("is_fd")).toBool(false);
    frame.transmitType =
        quint8(object.value(QStringLiteral("transmit_type")).toInt(0));
    frame.flags = quint8(object.value(QStringLiteral("flags")).toInt(0));
    if (object.value(QStringLiteral("brs")).toBool(false))
        frame.flags |= 0x01;

    QByteArray data;
    if (!readPayload(object, &data, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);
    if (data.size() > 64) {
        return json({{"error", QStringLiteral("CAN-FD 数据不能超过 64 字节")}},
                    QHttpServerResponse::StatusCode::BadRequest);
    }
    frame.data = data;
    frame.len = quint8(data.size());

    const int count = object.value(QStringLiteral("count")).toInt(1);
    const int intervalMs =
        object.value(QStringLiteral("interval_ms")).toInt(0);
    const bool idIncrease =
        object.value(QStringLiteral("id_increase")).toBool(false);
    if (count <= 0 || intervalMs < 0) {
        return json({{"error", QStringLiteral("count 必须大于 0，interval_ms 不能为负")}},
                    QHttpServerResponse::StatusCode::BadRequest);
    }
    emit owner->canfdSendRequested(frame, count, intervalMs, idIncrease);
    return accepted(QStringLiteral("canfd.send"));
}

QHttpServerResponse ApiWorker::Private::openEthernet(
    const QHttpServerRequest &request)
{
    if (!controlAllowed())
        return json({{"error", QStringLiteral("传输控制未启用")}},
                    QHttpServerResponse::StatusCode::Forbidden);
    QJsonObject object;
    QString error;
    if (!readJsonObject(request, &object, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);
    DHubEthernetConfig config;
    config.host = object.value(QStringLiteral("host")).toString().trimmed();
    config.port = quint16(object.value(QStringLiteral("port")).toInt(0));
    config.localAddress =
        object.value(QStringLiteral("local_address")).toString().trimmed();
    if (config.host.isEmpty() || config.port == 0) {
        return json({{"error", QStringLiteral("host 和 port 不能为空")}},
                    QHttpServerResponse::StatusCode::BadRequest);
    }
    transportStates[QStringLiteral("ethernet")] =
        TransportState{false, QStringLiteral("正在连接")};
    emit owner->ethernetOpenRequested(config);
    return accepted(QStringLiteral("ethernet.open"));
}

QHttpServerResponse ApiWorker::Private::sendLtmText(
    const QHttpServerRequest &request, const QString &kind)
{
    if (!controlAllowed())
        return json({{"error", QStringLiteral("传输控制未启用")}},
                    QHttpServerResponse::StatusCode::Forbidden);
    QJsonObject object;
    QString error;
    if (!readJsonObject(request, &object, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);
    QByteArray data;
    if (!readPayload(object, &data, &error))
        return json({{"error", error}}, QHttpServerResponse::StatusCode::BadRequest);
    if (kind == QStringLiteral("text"))
        emit owner->ltmTextRequested(data);
    else if (kind == QStringLiteral("target"))
        emit owner->ltmTargetRequested(data);
    else if (kind == QStringLiteral("pid_parameters"))
        emit owner->ltmPidParametersRequested(data);
    else
        emit owner->ltmPidPeriodRequested(data);
    return accepted(QStringLiteral("ltm.") + kind);
}


bool ApiWorker::Private::controlAllowed() const
{
    QHostAddress address;
    const bool loopbackAddress =
        config.listenAddress == QStringLiteral("localhost")
        || (address.setAddress(config.listenAddress)
            && address.isLoopback());
    return config.allowTransportControl && loopbackAddress;
}

bool ApiWorker::Private::readJsonObject(
    const QHttpServerRequest &request, QJsonObject *object, QString *error) const
{
    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(request.body(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        *error = QStringLiteral("请求体必须是 JSON 对象");
        return false;
    }
    *object = document.object();
    return true;
}

bool ApiWorker::Private::readPayload(
    const QJsonObject &object, QByteArray *data, QString *error) const
{
    const QJsonValue value = object.value(QStringLiteral("data"));
    if (!value.isString()) {
        *error = QStringLiteral("data 必须是字符串");
        return false;
    }
    const QString format =
        object.value(QStringLiteral("format")).toString(QStringLiteral("text"))
            .trimmed().toLower();
    if (format == QStringLiteral("hex")) {
        static const QRegularExpression separators(QStringLiteral("[\\s:\\-]"));
        static const QRegularExpression hexOnly(QStringLiteral("^[0-9a-fA-F]*$"));
        QString hex = value.toString();
        hex.remove(separators);
        if (hex.size() % 2 != 0 || !hexOnly.match(hex).hasMatch()) {
            *error = QStringLiteral("十六进制 data 格式无效");
            return false;
        }
        *data = QByteArray::fromHex(hex.toLatin1());
    } else if (format == QStringLiteral("base64")) {
        *data = QByteArray::fromBase64(value.toString().toLatin1());
    } else if (format == QStringLiteral("text")
               || format == QStringLiteral("utf8")) {
        *data = value.toString().toUtf8();
    } else {
        *error = QStringLiteral("format 只能为 text、utf8、hex 或 base64");
        return false;
    }
    if (data->isEmpty()) {
        *error = QStringLiteral("data 不能为空");
        return false;
    }
    return true;
}


QJsonObject ApiWorker::Private::eventJson(
    const EventRecord &record, bool useBase64) const
{
    QJsonObject object;
    object["sequence"] = qint64(record.sequence);
    object["type"] = record.event.type;
    object["message"] = record.event.message;

    if (!record.event.data.isEmpty()) {
        object["data_size"] = record.event.data.size();
        object["data"] =
            useBase64 ? QString::fromLatin1(record.event.data.toBase64())
                      : QString::fromLatin1(record.event.data.toHex(' '));
        object["data_encoding"] =
            useBase64 ? QStringLiteral("base64") : QStringLiteral("hex");
    }
    if (!record.event.ports.isEmpty())
        object["ports"] = QJsonArray::fromStringList(record.event.ports);

    if (!record.event.frames.isEmpty()) {
        QJsonArray frames;
        for (const DHubCanfdFrame &frame : record.event.frames) {
            QJsonObject item;
            item["id"] = qint64(frame.id);
            item["channel"] = int(frame.channel);
            item["is_fd"] = frame.isFd;
            item["flags"] = int(frame.flags);
            item["data"] =
                useBase64 ? QString::fromLatin1(frame.data.toBase64())
                          : QString::fromLatin1(frame.data.toHex(' '));
            frames.append(item);
        }
        object["data_encoding"] =
            useBase64 ? QStringLiteral("base64") : QStringLiteral("hex");
        object["frames"] = frames;
    }
    if (!record.event.rows.isEmpty()) {
        QJsonArray rows;
        for (const DHubCanfdFrameRow &row : record.event.rows) {
            QJsonObject item;
            item["sys_time"] = row.sysTime;
            item["dev_time"] = row.devTime;
            item["channel"] = row.channel;
            item["direction"] = row.direction;
            item["id"] = row.id;
            item["frame_format"] = row.frameFormat;
            item["frame_type"] = row.frameType;
            item["canfd_type"] = row.canfdType;
            item["dlc"] = row.dlc;
            item["data"] = row.data;
            rows.append(item);
        }
        object["rows"] = rows;
    }
    return object;
}


QHttpServerResponse ApiWorker::Private::accepted(
    const QString &operation) const
{
    return json({{"accepted", true},
                 {"operation", operation},
                 {"status_url", QStringLiteral("/api/v1/transports")},
                 {"events_url", QStringLiteral("/api/v1/transport/events")}},
                QHttpServerResponse::StatusCode::Accepted);
}


void ApiWorker::Private::registerControlRoutes(QHttpServer *httpServer)
{
    httpServer->route(
        QStringLiteral("/api/v1/transports"),
        QHttpServerRequest::Method::Get,
        [this]() { return transports(); });
    httpServer->route(
        QStringLiteral("/api/v1/serial/ports"),
        QHttpServerRequest::Method::Get,
        [this]() { return serialPorts(); });
    httpServer->route(
        QStringLiteral("/api/v1/transport/events"),
        QHttpServerRequest::Method::Get,
        [this](const QHttpServerRequest &request) {
            return transportEvents(request);
        });
    httpServer->route(
        QStringLiteral("/api/v1/serial/open"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &request) {
            return openSerial(request);
        });
    httpServer->route(
        QStringLiteral("/api/v1/serial/close"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &) {
            if (!controlAllowed())
                return json({{"error", QStringLiteral("传输控制未启用")}},
                            QHttpServerResponse::StatusCode::Forbidden);
            emit owner->serialCloseRequested();
            return accepted(QStringLiteral("serial.close"));
        });
    httpServer->route(
        QStringLiteral("/api/v1/serial/send"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &request) {
            return sendSerial(request);
        });
    httpServer->route(
        QStringLiteral("/api/v1/serial/protocol"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &request) {
            return setSerialProtocol(request);
        });
    httpServer->route(
        QStringLiteral("/api/v1/serial/period_send"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &request) {
            return startSerialPeriodSend(request);
        });
    httpServer->route(
        QStringLiteral("/api/v1/serial/stop_period_send"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &) {
            if (!controlAllowed())
                return json({{"error", QStringLiteral("传输控制未启用")}},
                            QHttpServerResponse::StatusCode::Forbidden);
            emit owner->serialStopPeriodSendRequested();
            return accepted(QStringLiteral("serial.stop_period_send"));
        });
    httpServer->route(
        QStringLiteral("/api/v1/canfd/open"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &request) {
            return openCanfd(request);
        });
    httpServer->route(
        QStringLiteral("/api/v1/canfd/close"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &) {
            if (!controlAllowed())
                return json({{"error", QStringLiteral("传输控制未启用")}},
                            QHttpServerResponse::StatusCode::Forbidden);
            emit owner->canfdCloseRequested();
            return accepted(QStringLiteral("canfd.close"));
        });
    httpServer->route(
        QStringLiteral("/api/v1/canfd/send"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &request) {
            return sendCanfd(request);
        });
    httpServer->route(
        QStringLiteral("/api/v1/canfd/stop_send"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &) {
            if (!controlAllowed())
                return json({{"error", QStringLiteral("传输控制未启用")}},
                            QHttpServerResponse::StatusCode::Forbidden);
            emit owner->canfdStopSendRequested();
            return accepted(QStringLiteral("canfd.stop_send"));
        });
    httpServer->route(
        QStringLiteral("/api/v1/ethernet/open"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &request) {
            return openEthernet(request);
        });
    httpServer->route(
        QStringLiteral("/api/v1/ethernet/close"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &) {
            if (!controlAllowed())
                return json({{"error", QStringLiteral("传输控制未启用")}},
                            QHttpServerResponse::StatusCode::Forbidden);
            emit owner->ethernetCloseRequested();
            return accepted(QStringLiteral("ethernet.close"));
        });
    httpServer->route(
        QStringLiteral("/api/v1/ltm/start"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &) {
            if (!controlAllowed())
                return json({{"error", QStringLiteral("传输控制未启用")}},
                            QHttpServerResponse::StatusCode::Forbidden);
            emit owner->ltmStartRequested();
            return accepted(QStringLiteral("ltm.start"));
        });
    httpServer->route(
        QStringLiteral("/api/v1/ltm/stop"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &) {
            if (!controlAllowed())
                return json({{"error", QStringLiteral("传输控制未启用")}},
                            QHttpServerResponse::StatusCode::Forbidden);
            emit owner->ltmStopRequested();
            return accepted(QStringLiteral("ltm.stop"));
        });
    httpServer->route(
        QStringLiteral("/api/v1/ltm/reset"),
        QHttpServerRequest::Method::Post,
        [this](const QHttpServerRequest &) {
            if (!controlAllowed())
                return json({{"error", QStringLiteral("传输控制未启用")}},
                            QHttpServerResponse::StatusCode::Forbidden);
            emit owner->ltmResetRequested();
            return accepted(QStringLiteral("ltm.reset"));
        });
    for (const QString &kind :
         {QStringLiteral("text"), QStringLiteral("target"),
          QStringLiteral("pid_parameters"), QStringLiteral("pid_period")}) {
        httpServer->route(
            QStringLiteral("/api/v1/ltm/") + kind,
            QHttpServerRequest::Method::Post,
            [this, kind](const QHttpServerRequest &request) {
                return sendLtmText(request, kind);
            });
    }
}
