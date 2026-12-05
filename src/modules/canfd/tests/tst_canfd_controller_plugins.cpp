#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QLibrary>
#include <QPluginLoader>
#include <QtTest>

#include "canfd_controller.h"
#include "canfd_manager.h"
#include "canable_timestamp.h"

class TestCanfdController : public CanfdController
{
public:
    TestCanfdController() : CanfdController(0) {}

    qint64 epochMs(quint64 timestampUs)
    {
        return deviceUsToEpochMs(timestampUs);
    }

    quint8 toDlc(int length)       { return lengthToDlc(length); }
    int fromDlc(quint8 dlc)        { return dlcToLength(dlc); }
    QString timing(quint32 baud, const CanfdBitTimingConst &limits,
                   double samplePoint, int targetTicks,
                   CanfdBitTiming &value)
    {
        return makeBitTiming(
            baud, 40000000, limits, samplePoint, targetTicks, value);
    }
    QByteArray timingBytes(const CanfdBitTiming &value)
    {
        return packTiming(value);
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
    void discoversControllerPlugins();
    void mapsFdDataLengths();
    void calculatesCommonBitTiming();
    void unwrapsCanableTimestamp();
    void opensCanableHardware();
    void calibratesFixedDeviceTimestamp();
};

void CanfdControllerPluginTest::discoversControllerPlugins()
{
    CanfdManager manager;
    manager.start();

    const QList<CanfdControllerInfo> controllers = manager.controllers();
    QCOMPARE(controllers.size(), 4);

    bool foundZqwl = false;
    bool foundCxkj = false;
    bool foundPcan = false;
    bool foundCanable = false;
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
        if (info.filePath.contains(QStringLiteral("/pcan/"))) {
            foundPcan = true;
            QLibrary runtime(
                QFileInfo(info.filePath).absolutePath()
                + QStringLiteral("/lib/PCANBasic.dll"));
            QVERIFY2(runtime.load(), qPrintable(runtime.errorString()));
            QVERIFY(runtime.resolve("CAN_InitializeFD"));
            QVERIFY(runtime.resolve("CAN_ReadFD"));
            QVERIFY(runtime.resolve("CAN_WriteFD"));
            runtime.unload();
        }
        if (info.filePath.contains(QStringLiteral("/canable/"))) {
            foundCanable = true;
            QLibrary runtime(
                QFileInfo(info.filePath).absolutePath()
                + QStringLiteral("/lib/libusb-1.0.dll"));
            QVERIFY2(runtime.load(), qPrintable(runtime.errorString()));
            QVERIFY(runtime.resolve("libusb_init"));
            QVERIFY(runtime.resolve("libusb_control_transfer"));
            QVERIFY(runtime.resolve("libusb_bulk_transfer"));
            runtime.unload();
        }
    }

    QVERIFY(foundZqwl);
    QVERIFY(foundCxkj);
    QVERIFY(foundPcan);
    QVERIFY(foundCanable);
    manager.stop();
}

void CanfdControllerPluginTest::mapsFdDataLengths()
{
    TestCanfdController controller;
    const int lengths[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 16, 20, 24, 32, 48, 64};
    for (int length : lengths) {
        QCOMPARE(controller.fromDlc(controller.toDlc(length)), length);
    }

    QCOMPARE(controller.fromDlc(controller.toDlc(10)), 12);
    QCOMPARE(controller.fromDlc(controller.toDlc(14)), 16);
    QCOMPARE(controller.fromDlc(controller.toDlc(30)), 32);
    QCOMPARE(controller.fromDlc(controller.toDlc(40)), 48);
}

void CanfdControllerPluginTest::calculatesCommonBitTiming()
{
    TestCanfdController controller;
    CanfdBitTimingConst limits;
    limits.tseg1Min = 1;
    limits.tseg1Max = 63;
    limits.tseg2Min = 1;
    limits.tseg2Max = 16;
    limits.sjwMax = 16;
    limits.brpMin = 1;
    limits.brpMax = 1024;

    CanfdBitTiming nominal;
    QVERIFY(controller.timing(1000000, limits, 0.80, 40, nominal).isEmpty());
    QCOMPARE(nominal.brp, 1U);
    QCOMPARE(nominal.propSeg, 1U);
    QCOMPARE(nominal.phaseSeg1, 30U);
    QCOMPARE(nominal.phaseSeg2, 8U);

    CanfdBitTiming data;
    QVERIFY(controller.timing(5000000, limits, 0.75, 16, data).isEmpty());
    QCOMPARE(data.brp, 1U);
    QCOMPARE(data.propSeg, 1U);
    QCOMPARE(data.phaseSeg1, 4U);
    QCOMPARE(data.phaseSeg2, 2U);
    QCOMPARE(controller.timingBytes(nominal).size(), 20);
}

void CanfdControllerPluginTest::unwrapsCanableTimestamp()
{
    CanableTimestamp timestamp;
    QCOMPARE(timestamp.extend(0xFFFFFFF0U), quint64(0xFFFFFFF0U));
    QCOMPARE(timestamp.extend(0x00000010U),
             quint64(0x100000010ULL));
    QCOMPARE(timestamp.extend(0x00000020U),
             quint64(0x100000020ULL));
    QCOMPARE(timestamp.extend(0x00000018U),
             quint64(0x100000020ULL));
}

void CanfdControllerPluginTest::opensCanableHardware()
{
    QString controllerPath;
    CanfdManager manager;
    manager.start();
    for (const CanfdControllerInfo &info : manager.controllers()) {
        if (info.vendor == 3) {
            controllerPath = info.filePath;
            break;
        }
    }
    manager.stop();
    QVERIFY(!controllerPath.isEmpty());

    QString error;
    CanfdController *controller =
        CanfdController::create(controllerPath, 3, error);
    QVERIFY2(controller, qPrintable(error));

    CanfdConfig config;
    config.vendor = 3;
    config.deviceType = 0;
    config.channels = 1;
    config.abitBaud = 1000000;
    config.dbitBaud = 2000000;
    error = controller->open(config);
    if (error.contains(QStringLiteral("未找到"))) {
        delete controller;
        QSKIP("CANable 硬件未连接");
    }
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(!controller->deviceInfo().isEmpty());
    QVERIFY(controller->isActive());

    CanfdFrame frame;
    frame.id = CANFD_MAKE_ID(0x123, false, false, false);
    frame.len = 8;
    frame.flags = 1;
    frame.channel = 0;
    frame.isFd = true;
    frame.data = QByteArray::fromHex("0001020304050607");
    error = controller->transmit(frame);
    QVERIFY2(error.isEmpty(), qPrintable(error));

    controller->close();
    delete controller;
}

void CanfdControllerPluginTest::calibratesFixedDeviceTimestamp()
{
    const qint64 beforeMs = QDateTime::currentMSecsSinceEpoch();
    const qint64 deviceUs = 100000000500LL;
    const quint64 highDeviceUs = 0xFFFFFFED131F5720ULL;

    TestCanfdController controller;
    const qint64 epochMs = controller.epochMs(deviceUs);
    QVERIFY(qAbs(epochMs - beforeMs) < 2000);

    TestCanfdController highController;
    const qint64 highEpochMs = highController.epochMs(highDeviceUs);
    QVERIFY(qAbs(highEpochMs - beforeMs) < 2000);
}

QTEST_MAIN(CanfdControllerPluginTest)

#include "tst_canfd_controller_plugins.moc"
