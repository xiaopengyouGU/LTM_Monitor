#include "api_manager.h"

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

ChannelData channelData(int channel, double time, double value)
{
    ChannelData data;
    data.channel = channel;
    data.times.append(time);
    data.values.append(value);
    return data;
}

} // namespace

class ApiManagerTest : public QObject
{
    Q_OBJECT

private slots:
    void servesCursorDataWithBoundedGap();
};

void ApiManagerTest::servesCursorDataWithBoundedGap()
{
    ApiConfig config;
    config.port = 0;
    config.maxBatches = 2;
    ApiManager api(config);
    QSignalSpy started(&api, &ApiManager::serverStarted);
    QVERIFY(started.isValid());

    api.start();
    QVERIFY(started.wait(3000));
    const QList<QVariant> startArgs = started.takeFirst();
    QVERIFY(startArgs.at(0).toBool());
    const quint16 port = startArgs.at(2).value<quint16>();
    QVERIFY(port != 0);

    api.appendChannelData({channelData(0, 1.0, 10.0), channelData(1, 1.0, 11.0)});
    api.appendChannelData({channelData(0, 2.0, 20.0), channelData(1, 2.0, 21.0)});
    api.appendChannelData({channelData(0, 3.0, 30.0), channelData(1, 3.0, 31.0)});
    QTest::qWait(100);

    const QJsonObject health = getJson(port, QStringLiteral("/api/v1/health"));
    QCOMPARE(health.value("status").toString(), QStringLiteral("ok"));
    QCOMPARE(health.value("latest_cursor").toInteger(), qint64(3));
    QCOMPARE(health.value("buffered_batches").toInt(), 2);

    const QJsonObject latest =
        getJson(port, QStringLiteral("/api/v1/data/latest?channels=1"));
    const QJsonArray latestBatches = latest.value("batches").toArray();
    QCOMPARE(latestBatches.size(), 1);
    const QJsonArray latestChannels =
        latestBatches.first().toObject().value("channels").toArray();
    QCOMPARE(latestChannels.size(), 1);
    QCOMPARE(latestChannels.first().toObject().value("channel").toInt(), 1);
    QCOMPARE(latestChannels.first().toObject().value("values").toArray()
                 .first().toDouble(), 31.0);

    const QJsonObject window =
        getJson(port, QStringLiteral("/api/v1/data?after_seq=0&limit=10"));
    QVERIFY(window.value("data_gap").toBool());
    QCOMPARE(window.value("first_cursor").toInteger(), qint64(2));
    QCOMPARE(window.value("next_cursor").toInteger(), qint64(3));
    QCOMPARE(window.value("batches").toArray().size(), 2);

    api.stop();
}

QTEST_GUILESS_MAIN(ApiManagerTest)

#include "tst_api_manager.moc"
