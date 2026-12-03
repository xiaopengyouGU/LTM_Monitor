#include <QCoreApplication>
#include <QDateTime>
#include <QPluginLoader>
#include <QtTest>

#include "canfd_controller.h"
#include "canfd_manager.h"

class TestCanfdController : public CanfdController
{
public:
    TestCanfdController() : CanfdController(0) {}

    qint64 epochMs(qint64 timestampUs)
    {
        return deviceUsToEpochMs(timestampUs);
    }

    QString open(const CanfdConfig &) override { return {}; }
    QString close() override { return {}; }
    bool isOpen() const override { return false; }
    bool isActive() override { return false; }
    int channelCount() const override { return 1; }
    QString transmit(const CanfdFrame &) override { return {}; }
    QString receive(int, QList<CanfdFrame> &) override { return {}; }
    uint32_t channelErrorCode(int) override { return 0; }
    QString deviceInfo() const override { return {}; }
};

class CanfdControllerPluginTest : public QObject
{
    Q_OBJECT

private slots:
    void discoversBothControllers();
    void calibratesFixedDeviceTimestamp();
};

void CanfdControllerPluginTest::discoversBothControllers()
{
    CanfdManager manager;
    manager.start();

    const QList<CanfdControllerInfo> controllers = manager.controllers();
    QCOMPARE(controllers.size(), 2);

    bool foundZqwl = false;
    bool foundCxkj = false;
    for (const CanfdControllerInfo &info : controllers) {
        QPluginLoader loader(info.filePath);
        QObject *instance = loader.instance();
        QVERIFY2(instance, qPrintable(loader.errorString()));

        auto *controller = dynamic_cast<CanfdController *>(instance);
        QVERIFY(controller);
        QCOMPARE(controller->apiVersion(), quint32(CANFD_CONTROLLER_API_VERSION));
        QCOMPARE(controller->vendor(), info.vendor);
        QVERIFY(!info.devices.isEmpty());

        if (info.filePath.contains(QStringLiteral("/zqwl/")))
            foundZqwl = true;
        if (info.filePath.contains(QStringLiteral("/cxkj/")))
            foundCxkj = true;
    }

    QVERIFY(foundZqwl);
    QVERIFY(foundCxkj);
    manager.stop();
}

void CanfdControllerPluginTest::calibratesFixedDeviceTimestamp()
{
    const qint64 beforeMs = QDateTime::currentMSecsSinceEpoch();
    const qint64 deviceUs = 100000000500LL;

    TestCanfdController controller;
    const qint64 epochMs = controller.epochMs(deviceUs);
    QVERIFY(qAbs(epochMs - beforeMs) < 2000);
}

QTEST_MAIN(CanfdControllerPluginTest)

#include "tst_canfd_controller_plugins.moc"
