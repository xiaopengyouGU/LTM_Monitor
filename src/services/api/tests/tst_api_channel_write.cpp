#include "api_manager.h"
#include "data_hub.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSignalSpy>
#include <QtTest>

class ApiChannelWriteTest : public QObject
{
    Q_OBJECT

private slots:
    void writesOneSynchronizedChannelBatch();
    void writesChannelSampleBatch();
    void rejectsWriteWhenDisabled();
};

void ApiChannelWriteTest::writesOneSynchronizedChannelBatch()
{
    DataHub hub;
    QString error;
    QVERIFY2(hub.start(&error), qPrintable(error));

    ApiConfig config;
    config.port = 0;
    ApiManager api(config);
    connect(&api, &ApiManager::channelBatchReceived,
            &hub, &DataHub::publishChannelBatch);
    QSignalSpy started(&api, &ApiManager::serverStarted);
    QSignalSpy batchSpy(&hub, &DataHub::channelDataReady);
    api.start();
    QVERIFY(started.wait(3000));
    const quint16 port =
        started.takeFirst().at(2).value<quint16>();
    QVERIFY(port != 0);

    QJsonObject body;
    body["first_channel"] = 10;
    body["values"] = QJsonArray{1.0, 2.0, 3.0, 4.0, 5.0};
    QNetworkRequest request(
        QUrl(QStringLiteral(
            "http://127.0.0.1:%1/api/v1/channels/batch").arg(port)));
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/json"));
    QNetworkAccessManager network;
    QNetworkReply *reply =
        network.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    QSignalSpy finished(reply, &QNetworkReply::finished);
    QVERIFY(finished.wait(3000));
    QCOMPARE(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
             202);
    reply->deleteLater();

    QTRY_COMPARE_WITH_TIMEOUT(batchSpy.count(), 1, 3000);
    const QList<ChannelData> batch =
        qvariant_cast<QList<ChannelData>>(batchSpy.takeFirst().at(0));
    QCOMPARE(batch.size(), 5);
    QCOMPARE(batch.first().channel, 10);
    QCOMPARE(batch.last().channel, 14);
    const double time = batch.first().times.first();
    for (const ChannelData &data : batch)
        QCOMPARE(data.times.first(), time);

    api.stop();
    hub.stop();
}

void ApiChannelWriteTest::writesChannelSampleBatch()
{
    DataHub hub;
    QString error;
    QVERIFY2(hub.start(&error), qPrintable(error));

    ApiConfig config;
    config.port = 0;
    ApiManager api(config);
    connect(&api, &ApiManager::channelSamplesReceived,
            &hub, &DataHub::publishChannelSamples);
    QSignalSpy started(&api, &ApiManager::serverStarted);
    QSignalSpy batchSpy(&hub, &DataHub::channelDataReady);
    api.start();
    QVERIFY(started.wait(3000));
    const quint16 port =
        started.takeFirst().at(2).value<quint16>();

    QJsonObject body;
    body["source_id"] = QStringLiteral("test.inject");
    body["first_channel"] = 3;
    body["channel_count"] = 1;
    body["times"] = QJsonArray{1.0, 1.001, 1.002};
    body["values"] = QJsonArray{10.0, 20.0, 30.0};
    QNetworkRequest request(
        QUrl(QStringLiteral(
            "http://127.0.0.1:%1/api/v1/channels/samples").arg(port)));
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/json"));
    QNetworkAccessManager network;
    QNetworkReply *reply =
        network.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    QSignalSpy finished(reply, &QNetworkReply::finished);
    QVERIFY(finished.wait(3000));
    QCOMPARE(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
             202);
    reply->deleteLater();

    QTRY_COMPARE_WITH_TIMEOUT(batchSpy.count(), 1, 3000);
    const QList<ChannelData> batch =
        qvariant_cast<QList<ChannelData>>(batchSpy.takeFirst().at(0));
    QCOMPARE(batch.size(), 1);
    QCOMPARE(batch.first().channel, 3);
    QCOMPARE(batch.first().times.size(), 3);
    QCOMPARE(batch.first().values, QList<double>({10.0, 20.0, 30.0}));

    api.stop();
    hub.stop();
}

void ApiChannelWriteTest::rejectsWriteWhenDisabled()
{
    ApiConfig config;
    config.port = 0;
    config.allowChannelWrite = false;
    ApiManager api(config);
    QSignalSpy started(&api, &ApiManager::serverStarted);
    api.start();
    QVERIFY(started.wait(3000));
    const quint16 port = started.takeFirst().at(2).value<quint16>();
    QVERIFY(port != 0);

    QJsonObject body;
    body["first_channel"] = 10;
    body["values"] = QJsonArray{1.0};
    QNetworkRequest request(
        QUrl(QStringLiteral(
            "http://127.0.0.1:%1/api/v1/channels/batch").arg(port)));
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/json"));
    QNetworkAccessManager network;
    QNetworkReply *reply =
        network.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    QSignalSpy finished(reply, &QNetworkReply::finished);
    QVERIFY(finished.wait(3000));
    QCOMPARE(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
             403);
    reply->deleteLater();
    api.stop();
}

QTEST_GUILESS_MAIN(ApiChannelWriteTest)

#include "tst_api_channel_write.moc"
