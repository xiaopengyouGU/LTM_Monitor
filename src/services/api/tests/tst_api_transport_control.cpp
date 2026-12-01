#include "api_manager.h"

#include <QEventLoop>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSignalSpy>
#include <QTimer>
#include <QtTest>

namespace {

QJsonObject requestJson(quint16 port, const QString &path,
                        const QByteArray &method,
                        const QJsonObject &body = {},
                        int *status = nullptr)
{
    QNetworkAccessManager manager;
    QNetworkRequest request(
        QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(port).arg(path)));
    request.setTransferTimeout(5000);
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/json"));

    QNetworkReply *reply = method == "GET"
                               ? manager.get(request)
                               : manager.post(
                                     request,
                                     QJsonDocument(body).toJson(QJsonDocument::Compact));
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, reply, &QNetworkReply::abort);
    timer.start(5000);
    loop.exec();

    if (status)
        *status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QJsonObject object =
        QJsonDocument::fromJson(reply->readAll()).object();
    reply->deleteLater();
    return object;
}

} // namespace

class ApiTransportControlTest : public QObject
{
    Q_OBJECT

private slots:
    void convertsHttpControlToManagerSignals();
    void exposesTransportStateAndEvents();
    void rejectsControlWhenDisabled();
    void handlesConcurrentControlRequests();
    void reportsGapAfterEventEviction();
};

void ApiTransportControlTest::convertsHttpControlToManagerSignals()
{
    ApiConfig config;
    config.port = 0;
    ApiManager api(config);
    QSignalSpy started(&api, &ApiManager::serverStarted);
    QSignalSpy serialOpen(&api, &ApiManager::serialOpenRequested);
    QSignalSpy serialSend(&api, &ApiManager::serialSendRequested);
    QSignalSpy canfdSend(&api, &ApiManager::canfdSendRequested);
    QSignalSpy ltmStart(&api, &ApiManager::ltmStartRequested);
    api.start();
    QVERIFY(started.wait(3000));
    const quint16 port = started.takeFirst().at(2).value<quint16>();
    QVERIFY(port != 0);

    int status = 0;
    QJsonObject response = requestJson(
        port, QStringLiteral("/api/v1/serial/open"), "POST",
        {{"port", 3}, {"baud", 115200}, {"data_bits", 8},
         {"stop_bits", 1}, {"check", 0}},
        &status);
    QCOMPARE(status, 202);
    QCOMPARE(response.value("accepted").toBool(), true);
    QCOMPARE(serialOpen.count(), 1);
    const DHubSerialConfig serial =
        serialOpen.takeFirst().at(0).value<DHubSerialConfig>();
    QCOMPARE(serial.port, 3);
    QCOMPARE(serial.baud, quint32(115200));

    response = requestJson(
        port, QStringLiteral("/api/v1/serial/send"), "POST",
        {{"format", "hex"}, {"data", "AA 55 01"}}, &status);
    QCOMPARE(status, 202);
    QCOMPARE(serialSend.count(), 1);
    QCOMPARE(serialSend.takeFirst().at(0).toByteArray(),
             QByteArray::fromHex("AA5501"));

    response = requestJson(
        port, QStringLiteral("/api/v1/canfd/send"), "POST",
        {{"id", "0x123"}, {"channel", 1}, {"is_fd", true},
         {"brs", true}, {"format", "hex"}, {"data", "01 02 03"},
         {"count", 2}, {"interval_ms", 10}, {"id_increase", true}},
        &status);
    QCOMPARE(status, 202);
    QCOMPARE(canfdSend.count(), 1);
    const QList<QVariant> args = canfdSend.takeFirst();
    const DHubCanfdFrame frame = args.at(0).value<DHubCanfdFrame>();
    QCOMPARE(frame.id, quint32(0x123));
    QCOMPARE(frame.channel, quint8(1));
    QVERIFY(frame.isFd);
    QVERIFY(frame.brs());
    QCOMPARE(frame.data, QByteArray::fromHex("010203"));
    QCOMPARE(args.at(1).toInt(), 2);
    QCOMPARE(args.at(2).toInt(), 10);
    QCOMPARE(args.at(3).toBool(), true);

    response = requestJson(
        port, QStringLiteral("/api/v1/ltm/start"), "POST", {}, &status);
    QCOMPARE(status, 202);
    QCOMPARE(ltmStart.count(), 1);
    api.stop();
}

void ApiTransportControlTest::exposesTransportStateAndEvents()
{
    ApiConfig config;
    config.port = 0;
    ApiManager api(config);
    QSignalSpy started(&api, &ApiManager::serverStarted);
    api.start();
    QVERIFY(started.wait(3000));
    const quint16 port = started.takeFirst().at(2).value<quint16>();

    api.setSerialPorts({QStringLiteral("COM1"), QStringLiteral("COM2")});
    api.setTransportState(QStringLiteral("serial"), true, QStringLiteral("已连接"));
    ApiTransportEvent event;
    event.type = QStringLiteral("serial.data");
    event.data = QByteArray::fromHex("0102");
    api.appendTransportEvent(event);
    QTest::qWait(100);

    int status = 0;
    QJsonObject response =
        requestJson(port, QStringLiteral("/api/v1/transports"), "GET", {}, &status);
    QCOMPARE(status, 200);
    QCOMPARE(response.value("serial").toObject().value("online").toBool(), true);
    QCOMPARE(response.value("serial").toObject()
                 .value("ports").toArray().size(), 2);

    response = requestJson(
        port, QStringLiteral("/api/v1/transport/events?after_seq=0&limit=20"),
        "GET", {}, &status);
    QCOMPARE(status, 200);
    QVERIFY(response.value("latest_cursor").toInteger() >= 2);
    const QJsonArray events = response.value("events").toArray();
    QVERIFY(!events.isEmpty());
    bool foundData = false;
    for (const QJsonValue &value : events) {
        const QJsonObject item = value.toObject();
        if (item.value("type").toString() == QStringLiteral("serial.data")) {
            foundData = true;
            QCOMPARE(item.value("data").toString(), QStringLiteral("01 02"));
            QCOMPARE(item.value("data_encoding").toString(),
                     QStringLiteral("hex"));
        }
    }
    QVERIFY(foundData);

    response = requestJson(
        port, QStringLiteral(
                  "/api/v1/transport/events?after_seq=0&limit=20&data_format=base64"),
        "GET", {}, &status);
    QCOMPARE(status, 200);
    QCOMPARE(response.value("data_format").toString(), QStringLiteral("base64"));
    for (const QJsonValue &value : response.value("events").toArray()) {
        const QJsonObject item = value.toObject();
        if (item.value("type").toString() == QStringLiteral("serial.data")) {
            QCOMPARE(item.value("data").toString(), QStringLiteral("AQI="));
        }
    }
    api.stop();
}

void ApiTransportControlTest::rejectsControlWhenDisabled()
{
    ApiConfig config;
    config.port = 0;
    config.allowTransportControl = false;
    ApiManager api(config);
    QSignalSpy started(&api, &ApiManager::serverStarted);
    api.start();
    QVERIFY(started.wait(3000));
    const quint16 port = started.takeFirst().at(2).value<quint16>();

    int status = 0;
    requestJson(port, QStringLiteral("/api/v1/ltm/start"), "POST", {}, &status);
    QCOMPARE(status, 403);
    api.stop();
}

void ApiTransportControlTest::handlesConcurrentControlRequests()
{
    constexpr int kRequests = 64;
    ApiConfig config;
    config.port = 0;
    ApiManager api(config);
    QSignalSpy started(&api, &ApiManager::serverStarted);
    QSignalSpy ltmStart(&api, &ApiManager::ltmStartRequested);
    api.start();
    QVERIFY(started.wait(3000));
    const quint16 port = started.takeFirst().at(2).value<quint16>();

    QNetworkAccessManager manager;
    QEventLoop loop;
    int pending = kRequests;
    int accepted = 0;
    QElapsedTimer timer;
    timer.start();
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeout.start(5000);
    for (int i = 0; i < kRequests; ++i) {
        QNetworkRequest request(
            QUrl(QStringLiteral("http://127.0.0.1:%1/api/v1/ltm/start").arg(port)));
        request.setHeader(QNetworkRequest::ContentTypeHeader,
                          QStringLiteral("application/json"));
        QNetworkReply *reply = manager.post(request, QByteArrayLiteral("{}"));
        QObject::connect(reply, &QNetworkReply::finished, &loop, [&, reply]() {
            if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()
                == 202) {
                ++accepted;
            }
            reply->deleteLater();
            if (--pending == 0)
                loop.quit();
        });
    }
    loop.exec();

    QCOMPARE(accepted, kRequests);
    QTRY_COMPARE_WITH_TIMEOUT(ltmStart.count(), kRequests, 3000);
    qInfo("API control stress: %d requests in %lld ms",
          kRequests, timer.elapsed());
    QVERIFY(timer.elapsed() < 5000);
    api.stop();
}

void ApiTransportControlTest::reportsGapAfterEventEviction()
{
    ApiConfig config;
    config.port = 0;
    config.maxTransportEvents = 16;
    ApiManager api(config);
    QSignalSpy started(&api, &ApiManager::serverStarted);
    api.start();
    QVERIFY(started.wait(3000));
    const quint16 port = started.takeFirst().at(2).value<quint16>();

    for (int i = 0; i < 40; ++i) {
        ApiTransportEvent event;
        event.type = QStringLiteral("test.event");
        event.message = QString::number(i);
        api.appendTransportEvent(event);
    }
    QTest::qWait(100);

    int status = 0;
    const QJsonObject response = requestJson(
        port, QStringLiteral("/api/v1/transport/events?after_seq=0&limit=100"),
        "GET", {}, &status);
    QCOMPARE(status, 200);
    QCOMPARE(response.value("latest_cursor").toInteger(), qint64(40));
    QCOMPARE(response.value("first_cursor").toInteger(), qint64(25));
    QCOMPARE(response.value("events").toArray().size(), 16);
    QCOMPARE(response.value("data_gap").toBool(), true);
    api.stop();
}

QTEST_GUILESS_MAIN(ApiTransportControlTest)

#include "tst_api_transport_control.moc"
