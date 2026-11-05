#include "dynamo.h"

#include <QSignalSpy>
#include <QtTest>

class DynamoManagerTest : public QObject
{
    Q_OBJECT

private slots:
    void startsAndStopsIdempotently();
    void refreshesPortsEvery30Ticks();
    void rejectsMissingPorts();
};

void DynamoManagerTest::startsAndStopsIdempotently()
{
    DynamoManager manager;
    manager.start();
    manager.start();
    manager.stop();
    manager.stop();
    manager.start();
    manager.stop();
}

void DynamoManagerTest::refreshesPortsEvery30Ticks()
{
    DynamoManager manager;
    QSignalSpy spy(&manager, &DynamoManager::refreshPortsRequested);
    manager.start();
    QVERIFY(spy.wait(1500));
    manager.stop();
}

void DynamoManagerTest::rejectsMissingPorts()
{
    DynamoManager manager;
    QSignalSpy spy(&manager, &DynamoManager::openFinished);
    manager.start();
    manager.open({});
    QVERIFY(spy.wait(3000));

    const QList<QVariant> args = spy.takeFirst();
    QVERIFY(!args.at(0).toBool());
    QCOMPARE(args.at(1).toString(), QStringLiteral("请选择两个串口"));
    manager.stop();
}

QTEST_GUILESS_MAIN(DynamoManagerTest)

#include "tst_dynamo_manager.moc"
