#include "api_manager.h"

#include <QElapsedTimer>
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
    request.setTransferTimeout(5000);
    QNetworkReply *reply = manager.get(request);

    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, reply, &QNetworkReply::abort);
    timer.start(5000);
    loop.exec();

    const QByteArray body = reply->readAll();
    reply->deleteLater();
    return QJsonDocument::fromJson(body).object();
}

QList<ChannelData> makeBatch(quint64 sequence)
{
    QList<ChannelData> batch;
    for (int channel = 0; channel < 8; ++channel) {
        ChannelData data;
        data.channel = channel;
        data.times.append(double(sequence) / 1000.0);
        data.values.append(double(sequence * 10 + channel));
        batch.append(data);
    }
    return batch;
}

} // namespace

class ApiStressTest : public QObject
{
    Q_OBJECT

private slots:
    void sustainedPublishAndConcurrentReads();
};

void ApiStressTest::sustainedPublishAndConcurrentReads()
{
    constexpr int kBatchCount = 2000;
    constexpr int kConcurrentRequests = 32;
    constexpr int kMaxBatches = 256;

    ApiConfig config;
    config.port = 0;
    config.maxBatches = kMaxBatches;
    ApiManager api(config);
    QSignalSpy started(&api, &ApiManager::serverStarted);
    api.start();
    QVERIFY(started.wait(3000));
    const QList<QVariant> startArgs = started.takeFirst();
    QVERIFY(startArgs.at(0).toBool());
    const quint16 port = startArgs.at(2).value<quint16>();

    QElapsedTimer publishTimer;
    publishTimer.start();
    for (int i = 0; i < kBatchCount; ++i)
        api.appendChannelData(makeBatch(quint64(i + 1)));

    QJsonObject health;
    QTRY_VERIFY_WITH_TIMEOUT(
        (health = getJson(port, QStringLiteral("/api/v1/health")))
                .value("latest_cursor").toInteger()
            == kBatchCount,
        10000);
    const qint64 publishMs = publishTimer.elapsed();
    QCOMPARE(health.value("buffered_batches").toInt(), kMaxBatches);
    QCOMPARE(health.value("dropped_batches").toInteger(),
             qint64(kBatchCount - kMaxBatches));

    const QJsonObject window =
        getJson(port, QStringLiteral("/api/v1/data?after_seq=0&limit=100"));
    QVERIFY(window.value("data_gap").toBool());
    QCOMPARE(window.value("first_cursor").toInteger(),
             qint64(kBatchCount - kMaxBatches + 1));
    QCOMPARE(window.value("batches").toArray().size(), 100);

    const QJsonObject tail =
        getJson(port, QStringLiteral(
                          "/api/v1/data?after_seq=1990&limit=100"));
    QVERIFY(!tail.value("data_gap").toBool());
    QCOMPARE(tail.value("next_cursor").toInteger(), qint64(kBatchCount));
    QCOMPARE(tail.value("batches").toArray().size(), 10);

    QNetworkAccessManager manager;
    QEventLoop loop;
    int pending = kConcurrentRequests;
    int succeeded = 0;
    QElapsedTimer readTimer;
    readTimer.start();
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeout.start(10000);

    for (int i = 0; i < kConcurrentRequests; ++i) {
        QNetworkRequest request(
            QUrl(QStringLiteral(
                     "http://127.0.0.1:%1/api/v1/data"
                     "?after_seq=1990&limit=100&channels=0,3,7")
                     .arg(port)));
        request.setTransferTimeout(5000);
        QNetworkReply *reply = manager.get(request);
        QObject::connect(reply, &QNetworkReply::finished, &loop, [&, reply]() {
            const QJsonObject object =
                QJsonDocument::fromJson(reply->readAll()).object();
            if (reply->error() == QNetworkReply::NoError
                && object.value("latest_cursor").toInteger() == kBatchCount
                && object.value("next_cursor").toInteger() == kBatchCount
                && object.value("batches").toArray().size() == 10) {
                ++succeeded;
            }
            reply->deleteLater();
            if (--pending == 0)
                loop.quit();
        });
    }
    loop.exec();

    const qint64 readMs = readTimer.elapsed();
    qInfo("API stress: publish=%lld ms, concurrent %d GET=%lld ms",
          publishMs, kConcurrentRequests, readMs);
    QCOMPARE(succeeded, kConcurrentRequests);
    QVERIFY2(publishMs < 5000,
             qPrintable(QStringLiteral("API 入站压力过大：%1 ms").arg(publishMs)));
    QVERIFY2(readMs < 10000,
             qPrintable(QStringLiteral("并发读取超时：%1 ms").arg(readMs)));

    api.stop();
}

QTEST_GUILESS_MAIN(ApiStressTest)

#include "tst_api_stress.moc"
