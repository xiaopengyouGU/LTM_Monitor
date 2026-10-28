#include "app_runtime.h"
#include "mainwindow.h"

#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QtTest>

namespace {

QJsonObject getJson(const QUrl &url)
{
    QNetworkAccessManager manager;
    QNetworkRequest request(url);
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

class AppRuntimeTest : public QObject
{
    Q_OBJECT

private slots:
    void startsAndStopsApplicationGraph();
};

void AppRuntimeTest::startsAndStopsApplicationGraph()
{
    AppRuntime runtime;
    qInfo("starting runtime");
    QVERIFY(runtime.start());
    QVERIFY(runtime.mainWindow() != nullptr);
    qInfo("waiting runtime");
    QTest::qWait(300);
    const QJsonObject health =
        getJson(QUrl(QStringLiteral("http://127.0.0.1:8787/api/v1/health")));
    QCOMPARE(health.value("status").toString(), QStringLiteral("ok"));
    qInfo("stopping runtime");
    runtime.stop();
    qInfo("runtime stopped");
}

QTEST_MAIN(AppRuntimeTest)

#include "tst_app_runtime.moc"
