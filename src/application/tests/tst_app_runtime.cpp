#include "app_runtime.h"
#include "mainwindow.h"

#include <QtTest>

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
    QTest::qWait(100);
    qInfo("stopping runtime");
    runtime.stop();
    qInfo("runtime stopped");
}

QTEST_MAIN(AppRuntimeTest)

#include "tst_app_runtime.moc"
