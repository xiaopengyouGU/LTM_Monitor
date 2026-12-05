#include "data_hub.h"
#include "data_hub_worker.h"
#include "canfd.h"
#include "justfloat_protocol.h"
#include "ltm_protocol.h"

#include <QSignalSpy>
#include <QElapsedTimer>
#include <QtTest>

#include <cstring>

class DHubServiceTest : public QObject
{
    Q_OBJECT

private slots:
    void startsAndStopsOwnedTransports();
    void emitsOneCompleteChannelBatch();
    void usesTransportSpecificTimeSteps();
    void keepsUnsignedCanfdDeviceTimestamps();
    void keepsSourceSwitchTimestampsMonotonic();
    void batchesChannelSamplesWithinWindow();
    void decodesFragmentedVofaJustFloat();
    void decodesStickyJustFloatFrames();
    void formatsCanfdRowsOnlyWhenVisible();
    void dropsOldestCanfdFramesWhenBufferIsFull();
    void leavesOrdinaryCanfdFramesOutOfChannelData();
    void throttlesChannelActualUpdates();
    void alignsExternalSampleTimeline();
    void handlesLargeExternalSampleBatch();
    void forwardsPluginConsoleText();
    void forwardsPluginConsoleTextThroughDataHub();
    void routesConsoleInputToRegisteredPlugin();
    void forwardsCommandMessages();
    void forwardsIapResponsePayload();
};

void DHubServiceTest::startsAndStopsOwnedTransports()
{
    DataHub runtime;
    QSignalSpy portsSpy(&runtime, &DataHub::serialPortsChanged);
    QVERIFY(portsSpy.isValid());
    QString error;
    QVERIFY2(runtime.start(&error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(portsSpy.count() > 0, 2000);
    QTRY_COMPARE_WITH_TIMEOUT(runtime.canfdControllers().size(), 4, 2000);
    runtime.stop();
}

void DHubServiceTest::emitsOneCompleteChannelBatch()
{
    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::channelDataReady);
    QVERIFY(spy.isValid());

    const float values[] = {1.25f, -2.5f, 42.0f};
    QByteArray payload(int(sizeof(values)), Qt::Uninitialized);
    std::memcpy(payload.data(), values, sizeof(values));

    LtmProtocol encoder;
    hub.do_serialDataUpdated(encoder.package(Data_Channel_ALL, payload));

    QCOMPARE(spy.count(), 1);
    const QList<ChannelData> batch =
        qvariant_cast<QList<ChannelData>>(spy.takeFirst().at(0));
    QCOMPARE(batch.size(), 3);
    for (int i = 0; i < batch.size(); ++i) {
        QCOMPARE(batch.at(i).channel, i);
        QCOMPARE(batch.at(i).times.size(), 1);
        QCOMPARE(batch.at(i).values.size(), 1);
        QCOMPARE(batch.at(i).values.first(), double(values[i]));
    }
}

void DHubServiceTest::usesTransportSpecificTimeSteps()
{
    const float values[] = {1.0f};
    QByteArray payload(int(sizeof(values)), Qt::Uninitialized);
    std::memcpy(payload.data(), values, sizeof(values));
    LtmProtocol encoder;
    const QByteArray frame = encoder.package(Data_Channel_ALL, payload);

    DHubWorker network;
    QSignalSpy networkSpy(&network, &DHubWorker::channelDataReady);
    QList<double> networkTimes;
    connect(&network, &DHubWorker::channelDataReady, &network,
            [&networkTimes](const QList<ChannelData> &batch) {
                networkTimes.append(batch.first().times.first());
            });
    network.do_ethernetDataUpdated(frame);
    QTest::qWait(17);
    network.do_ethernetDataUpdated(frame);
    QCOMPARE(networkSpy.count(), 2);
    QCOMPARE(networkTimes.size(), 2);
    QVERIFY(networkTimes.at(1) - networkTimes.at(0) >= 0.001);

    DHubWorker serial;
    QSignalSpy serialSpy(&serial, &DHubWorker::channelDataReady);
    QList<double> serialTimes;
    connect(&serial, &DHubWorker::channelDataReady, &serial,
            [&serialTimes](const QList<ChannelData> &batch) {
                serialTimes.append(batch.first().times.first());
            });
    serial.do_serialDataUpdated(frame);
    QTest::qWait(17);
    serial.do_serialDataUpdated(frame);
    QCOMPARE(serialSpy.count(), 2);
    QCOMPARE(serialTimes.size(), 2);
    QVERIFY(serialTimes.at(1) - serialTimes.at(0) >= 0.0025);
}

void DHubServiceTest::keepsUnsignedCanfdDeviceTimestamps()
{
    const float values[] = {1.0f};
    QByteArray payload(int(sizeof(values)), Qt::Uninitialized);
    std::memcpy(payload.data(), values, sizeof(values));

    LtmProtocol encoder;
    const QByteArray ltmFrame =
        encoder.package(Data_Channel_ALL, payload);
    const quint64 firstTimestamp = 0xFFFFFFED131F5720ULL;

    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::channelDataReady);
    QList<CanfdFrame> frames;
    for (quint64 offset : {quint64(0), quint64(1000), quint64(2000),
                           quint64(3000)}) {
        CanfdFrame frame;
        frame.id = LTM_CANFD_SEND_ID;
        frame.len = quint8(ltmFrame.size());
        frame.timestampUs = firstTimestamp + offset;
        frame.data = ltmFrame;
        frames.append(frame);
    }

    QList<double> times;
    const auto collect = [&]() {
        const QList<ChannelData> batch =
            qvariant_cast<QList<ChannelData>>(spy.takeFirst().at(0));
        times.append(batch.first().times);
    };

    hub.do_canfdDataUpdated(frames.mid(0, 3));
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 500);
    collect();

    QTest::qWait(16);
    hub.do_canfdDataUpdated({frames.last()});
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 500);
    collect();

    QCOMPARE(times.size(), 4);
    QVERIFY(qAbs(times.at(1) - times.at(0) - 0.001) < 1e-9);
    QVERIFY(qAbs(times.at(2) - times.at(1) - 0.001) < 1e-9);
    QVERIFY(qAbs(times.at(3) - times.at(2) - 0.001) < 1e-9);
}

void DHubServiceTest::keepsSourceSwitchTimestampsMonotonic()
{
    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::channelDataReady);
    hub.publishChannelBatch(0, {1.0});
    QCOMPARE(spy.count(), 1);
    const double externalTime =
        qvariant_cast<QList<ChannelData>>(spy.takeFirst().at(0))
            .first().times.first();

    QTest::qWait(20);
    hub.setSerialProtocol(Prot_VOFA);
    hub.do_serialDataUpdated(
        QByteArray::fromHex("000000400000807F"));
    QCOMPARE(spy.count(), 1);
    const double serialTime =
        qvariant_cast<QList<ChannelData>>(spy.takeFirst().at(0))
            .first().times.first();
    QVERIFY(serialTime >= externalTime + 0.015);
}

void DHubServiceTest::batchesChannelSamplesWithinWindow()
{
    const float values[] = {1.0f};
    QByteArray payload(int(sizeof(values)), Qt::Uninitialized);
    std::memcpy(payload.data(), values, sizeof(values));
    LtmProtocol encoder;
    const QByteArray frame = encoder.package(Data_Channel_ALL, payload);

    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::channelDataReady);
    hub.do_serialDataUpdated(frame + frame + frame + frame);
    QCOMPARE(spy.count(), 1);
    QTest::qWait(17);
    hub.do_serialDataUpdated(frame);
    QCOMPARE(spy.count(), 2);

    const QList<ChannelData> batch =
        qvariant_cast<QList<ChannelData>>(spy.at(1).at(0));
    QCOMPARE(batch.size(), 1);
    QCOMPARE(batch.first().times.size(), 4);
    QCOMPARE(batch.first().values.size(), 4);
}

void DHubServiceTest::decodesFragmentedVofaJustFloat()
{
    DHubWorker hub;
    hub.setSerialProtocol(Prot_VOFA);
    QSignalSpy spy(&hub, &DHubWorker::channelDataReady);
    const QByteArray frame = QByteArray::fromHex(
        "0000803F000020400000807F");

    hub.do_serialDataUpdated(frame.left(frame.size() - 2));
    QCOMPARE(spy.count(), 0);
    hub.do_serialDataUpdated(frame.right(2));
    QCOMPARE(spy.count(), 1);

    const QList<ChannelData> batch =
        qvariant_cast<QList<ChannelData>>(spy.takeFirst().at(0));
    QCOMPARE(batch.size(), 2);
    QCOMPARE(batch.at(0).channel, 0);
    QCOMPARE(batch.at(0).values.first(), 1.0);
    QCOMPARE(batch.at(1).channel, 1);
    QCOMPARE(batch.at(1).values.first(), 2.5);
    QCOMPARE(batch.at(0).times.first(), batch.at(1).times.first());
}

void DHubServiceTest::decodesStickyJustFloatFrames()
{
    JustFloatProtocol protocol;
    const QByteArray frame = QByteArray::fromHex(
        "0000803F000020400000807F");
    protocol.receive(frame + frame);

    QList<double> values;
    QVERIFY(protocol.process(values));
    QCOMPARE(values, QList<double>({1.0, 2.5}));
    QVERIFY(protocol.process(values));
    QCOMPARE(values, QList<double>({1.0, 2.5}));
    QVERIFY(!protocol.process(values));
}

void DHubServiceTest::formatsCanfdRowsOnlyWhenVisible()
{
    DHubWorker hub;
    QSignalSpy receivedSpy(&hub, &DHubWorker::canfdRowsReceived);
    QSignalSpy sentSpy(&hub, &DHubWorker::canfdRowsSent);

    CanfdFrame frame;
    frame.id = 0x123;
    frame.len = 2;
    frame.data = QByteArray::fromHex("AABB");
    hub.do_canfdDataUpdated({frame});
    hub.do_canfdFramesSent({frame});
    QCOMPARE(receivedSpy.count(), 0);
    QCOMPARE(sentSpy.count(), 0);

    hub.setCanfdTableVisible(true);
    hub.do_canfdDataUpdated({frame});
    hub.do_canfdFramesSent({frame});
    QCOMPARE(receivedSpy.count(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(receivedSpy.count(), 1, 500);
    QTRY_COMPARE_WITH_TIMEOUT(sentSpy.count(), 1, 500);
    const QList<DHubCanfdFrameRow> rows =
        qvariant_cast<QList<DHubCanfdFrameRow>>(receivedSpy.first().at(0));
    QCOMPARE(rows.size(), 2);
    QCOMPARE(rows.first().sysTime, QStringLiteral("-"));
    QCOMPARE(rows.first().devTime, QStringLiteral("-"));
    QCOMPARE(rows.first().id, QStringLiteral("0x123"));
    QCOMPARE(rows.first().data, QStringLiteral("02| AA BB"));

    sentSpy.clear();
    hub.do_canfdFramesSent({frame, frame, frame});
    QCOMPARE(sentSpy.count(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(sentSpy.count(), 1, 500);
    const QList<DHubCanfdFrameRow> sentRows =
        qvariant_cast<QList<DHubCanfdFrameRow>>(sentSpy.first().at(0));
    QCOMPARE(sentRows.size(), 3);
}

void DHubServiceTest::dropsOldestCanfdFramesWhenBufferIsFull()
{
    DHubWorker hub;
    QSignalSpy rowsSpy(&hub, &DHubWorker::canfdRowsReceived);
    QSignalSpy droppedSpy(&hub, &DHubWorker::canfdDropped);
    hub.setCanfdTableVisible(true);

    QList<CanfdFrame> frames;
    frames.reserve(300);
    for (quint32 i = 0; i < 300; ++i) {
        CanfdFrame frame;
        frame.id = i;
        frame.timestampUs = i + 1;
        frames.append(frame);
    }
    hub.do_canfdDataUpdated(frames);

    QCOMPARE(droppedSpy.count(), 1);
    QCOMPARE(droppedSpy.first().at(0).toInt(), 44);
    QTRY_COMPARE_WITH_TIMEOUT(rowsSpy.count(), 1, 500);
    const QList<DHubCanfdFrameRow> rows =
        qvariant_cast<QList<DHubCanfdFrameRow>>(rowsSpy.first().at(0));
    QCOMPARE(rows.size(), 256);
    QCOMPARE(rows.first().id, QStringLiteral("0x2C"));
    QCOMPARE(rows.last().id, QStringLiteral("0x12B"));
}

void DHubServiceTest::leavesOrdinaryCanfdFramesOutOfChannelData()
{
    DHubWorker hub;
    QSignalSpy channelSpy(&hub, &DHubWorker::channelDataReady);
    CanfdFrame frame;
    frame.id = 0x123;
    frame.len = 2;
    frame.data = QByteArray::fromHex("AABB");

    hub.do_canfdDataUpdated({frame});
    QTest::qWait(60);
    QCOMPARE(channelSpy.count(), 0);
}

void DHubServiceTest::throttlesChannelActualUpdates()
{
    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::channelActualChanged);
    QTest::qWait(55);

    hub.publishChannelBatch(0, {1.0});
    QCOMPARE(spy.count(), 1);
    hub.publishChannelBatch(0, {2.0});
    QCOMPARE(spy.count(), 1);

    QTest::qWait(55);
    hub.publishChannelBatch(0, {3.0});
    QCOMPARE(spy.count(), 2);
}

void DHubServiceTest::alignsExternalSampleTimeline()
{
    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::channelDataReady);
    QVERIFY(spy.isValid());

    hub.publishChannelSamples(
        QStringLiteral("test.rtt"), 16, 2,
        {0.0, 0.001, 0.002},
        {1.0, 10.0, 2.0, 20.0, 3.0, 30.0});
    QCOMPARE(spy.count(), 1);

    const QList<ChannelData> first =
        qvariant_cast<QList<ChannelData>>(spy.takeFirst().at(0));
    QCOMPARE(first.size(), 2);
    QCOMPARE(first.at(0).channel, 16);
    QCOMPARE(first.at(1).channel, 17);
    QCOMPARE(first.at(0).times.size(), 3);
    QVERIFY(qAbs(first.at(0).times.at(1) - first.at(0).times.at(0)
                 - 0.001) < 1e-9);
    QCOMPARE(first.at(0).times, first.at(1).times);

    const double firstEnd = first.at(0).times.last();
    QTest::qWait(20);
    hub.publishChannelSamples(
        QStringLiteral("test.rtt"), 16, 2,
        {0.0, 0.001},
        {4.0, 40.0, 5.0, 50.0});
    QCOMPARE(spy.count(), 1);

    const QList<ChannelData> restarted =
        qvariant_cast<QList<ChannelData>>(spy.takeFirst().at(0));
    QCOMPARE(restarted.size(), 2);
    QVERIFY(restarted.at(0).times.first() > firstEnd);
    QCOMPARE(restarted.at(0).times, restarted.at(1).times);
}

void DHubServiceTest::handlesLargeExternalSampleBatch()
{
    constexpr int kSamples = 100000;
    constexpr int kChannels = 4;

    QList<double> times;
    QList<double> values;
    times.reserve(kSamples);
    values.reserve(kSamples * kChannels);
    for (int sample = 0; sample < kSamples; ++sample) {
        times.append(double(sample) * 0.0001);
        for (int channel = 0; channel < kChannels; ++channel)
            values.append(double(sample) + double(channel) / 4.0);
    }

    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::channelDataReady);
    QElapsedTimer timer;
    timer.start();
    hub.publishChannelSamples(
        QStringLiteral("stress.rtt"), 20, kChannels, times, values);
    const qint64 elapsedMs = timer.elapsed();

    QCOMPARE(spy.count(), 1);
    const QList<ChannelData> batch =
        qvariant_cast<QList<ChannelData>>(spy.takeFirst().at(0));
    QCOMPARE(batch.size(), kChannels);
    for (const ChannelData &channel : batch)
        QCOMPARE(channel.times.size(), kSamples);
    QVERIFY2(elapsedMs < 5000,
             qPrintable(QStringLiteral("large batch took %1 ms")
                            .arg(elapsedMs)));
}

void DHubServiceTest::forwardsPluginConsoleText()
{
    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::consoleTextReady);
    QVERIFY(spy.isValid());

    hub.publishConsoleText(QStringLiteral("RTT: boot complete\n"));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toString(),
             QStringLiteral("RTT: boot complete\n"));
}

void DHubServiceTest::forwardsPluginConsoleTextThroughDataHub()
{
    DataHub runtime;
    QSignalSpy spy(&runtime, &DataHub::consoleTextReady);
    QString error;
    QVERIFY2(runtime.start(&error), qPrintable(error));

    runtime.publishConsoleText(QStringLiteral("RTT: ready\n"));
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 1000);
    QCOMPARE(spy.first().at(0).toString(), QStringLiteral("RTT: ready\n"));
    runtime.stop();
}

void DHubServiceTest::routesConsoleInputToRegisteredPlugin()
{
    DataHub runtime;
    QByteArray received;
    runtime.setConsoleInputHandler(
        QStringLiteral("test.rtt"),
        [&received](const QByteArray &data) {
            received = data;
            return true;
        });

    QVERIFY(runtime.sendConsoleInput(QByteArray("help\n")));
    QCOMPARE(received, QByteArray("help\n"));

    runtime.clearConsoleInputHandler(QStringLiteral("other"));
    received.clear();
    QVERIFY(runtime.sendConsoleInput(QByteArray("status\n")));
    QCOMPARE(received, QByteArray("status\n"));

    runtime.clearConsoleInputHandler(QStringLiteral("test.rtt"));
    QVERIFY(!runtime.sendConsoleInput(QByteArray("fallback")));
}

void DHubServiceTest::forwardsCommandMessages()
{
    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::textOrCommandReceived);
    QVERIFY(spy.isValid());

    LtmProtocol encoder;
    hub.do_serialDataUpdated(
        encoder.package(Data_CMD_Start, QByteArray("ok")));

    QCOMPARE(spy.count(), 1);
    const QList<QVariant> args = spy.takeFirst();
    QCOMPARE(args.at(0).value<DHubMessageType>(), DHubMessage_Start);
    QCOMPARE(args.at(2).toByteArray(), QByteArray("ok"));
}

void DHubServiceTest::forwardsIapResponsePayload()
{
    DHubWorker hub;
    QSignalSpy spy(&hub, &DHubWorker::serialUserDataReceived);
    QVERIFY(spy.isValid());

    const QByteArray payload("uds-response");
    LtmProtocol encoder;
    hub.do_serialDataUpdated(
        encoder.package(Data_User_Defined, payload));

    QCOMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toByteArray(), payload);
}

QTEST_GUILESS_MAIN(DHubServiceTest)

#include "tst_data_hub_service.moc"
