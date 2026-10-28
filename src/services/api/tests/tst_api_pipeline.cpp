#include "api_manager.h"
#include "data_hub.h"
#include "i_data_hub_service.h"
#include "ltm_protocol.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSignalSpy>
#include <QTimer>
#include <QtTest>

#include <cstring>

namespace {

QJsonObject getJson(quint16 port, const QString &path)
{
    QNetworkAccessManager manager;
    QNetworkRequest request(
        QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(port).arg(path)));
    request.setTransferTimeout(3000);
    QNetworkReply *reply = manager.get(request);

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, reply, &QNetworkReply::abort);
    timer.start(3000);
    loop.exec();

    const QByteArray body = reply->readAll();
    reply->deleteLater();
    return QJsonDocument::fromJson(body).object();
}

} // namespace

class ApiPipelineTest : public QObject
{
    Q_OBJECT

private slots:
    void sameBatchFeedsChartSideAndApi();
};

void ApiPipelineTest::sameBatchFeedsChartSideAndApi()
{
    ApiConfig config;
    config.port = 0;
    ApiManager api(config);
    QSignalSpy started(&api, &ApiManager::serverStarted);

    DataHub hub;
    int chartConsumerBatches = 0;
    connect(&hub, &IDataHubService::channelDataReady, &hub,
            [&chartConsumerBatches](const QList<ChannelData> &data) {
                if (!data.isEmpty())
                    ++chartConsumerBatches;
            });
    connect(&hub, &IDataHubService::channelDataReady,
            &api, &ApiManager::appendChannelData);

    api.start();
    QVERIFY(started.wait(3000));
    const QList<QVariant> args = started.takeFirst();
    QVERIFY(args.at(0).toBool());
    const quint16 port = args.at(2).value<quint16>();

    const float values[] = {12.5f, 25.0f, 50.0f};
    QByteArray payload(int(sizeof(values)), Qt::Uninitialized);
    std::memcpy(payload.data(), values, sizeof(values));
    LtmProtocol encoder;
    hub.do_serialDataUpdated(encoder.package(Data_Channel_ALL, payload));

    QCOMPARE(chartConsumerBatches, 1);
    QTest::qWait(100);

    const QJsonObject latest =
        getJson(port, QStringLiteral("/api/v1/data/latest"));
    QCOMPARE(latest.value("latest_cursor").toInteger(), qint64(1));
    const QJsonArray batches = latest.value("batches").toArray();
    QCOMPARE(batches.size(), 1);
    const QJsonArray channels =
        batches.first().toObject().value("channels").toArray();
    QCOMPARE(channels.size(), 3);
    QCOMPARE(channels.at(0).toObject().value("values").toArray()
                 .first().toDouble(), 12.5);
    QCOMPARE(channels.at(2).toObject().value("values").toArray()
                 .first().toDouble(), 50.0);

    api.stop();
}

QTEST_GUILESS_MAIN(ApiPipelineTest)

#include "tst_api_pipeline.moc"
