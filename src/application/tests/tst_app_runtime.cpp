#include "app_runtime.h"
#include "mainwindow.h"

#include <QEventLoop>
#include <QComboBox>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QMenu>
#include <QMenuBar>
#include <QTimer>
#include <QtTest>

#include <algorithm>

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
    QMenu *pluginMenu = nullptr;
    const QList<QAction *> menuBarActions =
        runtime.mainWindow()->menuBar()->actions();
    for (QAction *menuAction : menuBarActions) {
        if (menuAction->menu()
            && menuAction->menu()->objectName()
                == QStringLiteral("pluginMenu")) {
            pluginMenu = menuAction->menu();
            break;
        }
    }
    QVERIFY(pluginMenu);
    QCOMPARE(pluginMenu->contextMenuPolicy(), Qt::CustomContextMenu);
    const QList<QAction *> pluginActions = pluginMenu->actions();
    QVERIFY(std::any_of(
        pluginActions.cbegin(), pluginActions.cend(),
        [](const QAction *action) {
            return action->objectName()
                == QStringLiteral("importPluginAction");
        }));
    qInfo("waiting runtime");
    QTest::qWait(300);
    const QJsonObject health =
        getJson(QUrl(QStringLiteral("http://127.0.0.1:8787/api/v1/health")));
    QCOMPARE(health.value("status").toString(), QStringLiteral("ok"));
    QComboBox *portCombo =
        runtime.mainWindow()->findChild<QComboBox *>(QStringLiteral("comboPort"));
    QVERIFY(portCombo);
    QTRY_VERIFY_WITH_TIMEOUT(portCombo->count() > 0, 3000);
    qInfo("stopping runtime");
    runtime.stop();
    qInfo("runtime stopped");
}

QTEST_MAIN(AppRuntimeTest)

#include "tst_app_runtime.moc"
